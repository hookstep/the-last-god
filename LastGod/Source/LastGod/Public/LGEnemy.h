// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A foe of Chapter I: the Ashbound raiders, the hunter, and Veyr the Hollow Warden. The brain is a state machine (idle,
// chase on a ring or with the attack token, wind-up, strike, recover) plus the
// v0.10 reactions (flinch / stagger by weight, launch and juggle with decaying lift, knockdown and get-up, a shove
// along the blow, wall bounce). The states map one to one onto StateTree tasks when the
// designers want to author it as an asset; the token itself is ULGAttackTokenSubsystem.
#pragma once

#include "CoreMinimal.h"
#include "LGCore/LGDifficulty.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "CollisionQueryParams.h"
#include "LGTypes.h"
#include "LGFootsteps.h"
#include "LGCore/LGPoise.h"
#include "LGCore/LGBossMoves.h"
#include "LGCore/LGVeyr.h"
#include "LGCore/LGHammer.h"
#include "LGCore/LGMardunFight.h"
#include "LGCore/LGThornFight.h"
#include "LGCore/LGFoeBrain.h"
#include "LGCore/LGFoePose.h"
#include "LGCore/LGFoeFall.h"
#include "LGCore/LGFoeLedge.h"
#include "LGCore/LGFeet.h"
#include "LGCore/LGHem.h"
#include "LGEnemy.generated.h"

class ULGHealthComponent;
class UStaticMeshComponent;
class ALGCharacter;
class UMaterialInterface;

// how the token holder comes in: a leaping lunge from ~4 m, a two-blow combo, or a single cut
enum class ELGFoePlan : uint8 { None, Single, Combo, Lunge };

// a foe is dressed as it spawns (its Bosses.json body and materials), and
// the engine's PSO precaching (r.PSOPrecache.ProxyCreationStrategy=1) held the body's scene proxy back until every
// pipeline for it had compiled, which a two-core Mali takes that long to do. A foe's body never waits: it is drawn at once
// (a pipeline still compiling is built on first use, a short hitch at worst), and ALGGameMode::WarmFoeBodies precaches
// every body in the first seconds of play (after the loading gate), so that rarely happens. lg.FoeWaitForPSOs=1 restores the engine's wait.
UCLASS()
class LASTGOD_API ULGFoeMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	virtual void PrecachePSOs() override; virtual void FinalizeBoneTransform() override; // (a boss's legs set on their own ground as the pose is finished, before it is shown: ALGEnemy::PlaceLegs)
};

UCLASS()
class LASTGOD_API ALGEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ALGEnemy(const FObjectInitializer& ObjectInitializer);

	// Set the kind and health before or right after spawning (ALGGameMode does).
	void Configure(ELGFoeKind InKind, float InHealth);
	void DefendLane(class ALGDrumback* Mount);
	// (the war-beast coming at him, a guard beside its line throws himself clear: Way in cm, over Seconds)
	void DiveAside(const FVector& Way, float Seconds);
	bool IsDiving() const { return DiveLeft > 0.f; }

	// A blow from Arin. Returns the hit-stop it earned (0 if it did not land).
	float ReceiveHit(const FLGHit& Hit);
	// Hauled by a hook: held reeling while it is dragged in.
	void HoldStagger(float Seconds);
	// A parry from Arin: thrown into a long stagger, shoved back.
	void Parried(const FVector& From, float Seconds);
	// A perfect dodge: this foe's recovery runs 0.45 s longer.
	void Punish() { bPunished = true; bPerfectRest = true; }

	// QA staging (the move bot): a passive foe that only turns to face Arin and never takes the attack token, a forced
	// wind-up of a normal strike that lands in Seconds, and a throw into the air (a juggle in progress).
	void SetDummy(bool bOn) { bDummy = bOn; }
	// QA (-devQAMode=look): Mardun's link shows and is hooked at once (the freeze struggle in the shots)
	void QAHookShackle();
	// seconds into Mardun's freeze, or -1 when he is not frozen (the struggle and its countdown)
	float GetFreezeElapsed() const { return FrozenLeft > 0.f ? FreezeT : -1.f; }
	// a staged foe that stands where it was put (blade spec v2 13: "standing still"; it walked in to 3.5 m and
	// stood 2 m from Arin in every capture)
	void SetDummyStill(bool bOn) { bDummyStill = bOn; }
	// (the Drumback's trampled guards: dropped while Arin rides past, the orbs hung in the shot as floating lights)
	bool bNoOrbs = false;
	// (the same yard: this one leaves everything but the heart that heals him, Db::FTuning::Hearts)
	bool bNoHeart = false;
	bool IsDummy() const { return bDummy; }
	bool IsOutOfAim() const { return bDummy; } // (part 13: her body has no mind of its own, and is aimed at all the same)
	void ForceWindup(float Seconds);
	void ForceAir(float UpCm, float VerticalSpeed);

	// grabs and the finisher: a small foe is "open" (grabbable)
	// for a moment after a parry, a heavy or knockdown blow, a power hit or a wall bounce, while down, or at 30% health
	// or less; a boss or giant fills a Break gauge and is "broken" (finishable) for 3 s at 100
	bool IsSmallKind() const;
	bool IsOpen() const;
	void SetOpen(float Seconds) { OpenLeft = FMath::Max(OpenLeft, Seconds); }
	bool IsBigFoe() const { return IsBoss() || IsGiant(); }
	void AddBreak(float Amount);
	bool IsBroken() const { return BrokenLeft > 0.f; }
	// until the next look at whether the body overlaps solid scenery (LGSolid::PushOut)
	float SolidCheck = 0.f;
	// when the far-and-unseen check runs next (ALGEnemy::Tick)
	float FarCheck = 0.f;
	// a boss's blow started from beyond his reach (he waited too long): he closes in at the start of the strike
	bool bCloseIn = false;
	bool IsHeld() const { return State == ELGFoeState::Held; }
	// speed gate: moved by a shove (a blow's knock-back, an evasion, a side-step), not by its own legs
	bool IsShoved() const { return Knock.SizeSquared() > 400.f || EvadeLeft > 0.f; }
	float GetBreak() const { return Break; }
	void FinishBreak() { BrokenLeft = 0.f; Break = 0.f; BreakLock = 8.f; }
	// seized: Held (no AI, flying, ignores pawns) until released on the ground (down) or thrown (airborne)
	void SetHeld();
	void PoseHeldSlam();
	void ReleaseHeld(bool bThrown, const FVector& Velocity = FVector::ZeroVector);
	void ForceDown(float Seconds);
	// Ember Spike: the next landing bounces it back up once
	void Spike() { bSpiked = true; }

	UFUNCTION(BlueprintPure, Category = "Foe") ELGFoeKind GetKind() const { return Kind; }
	UFUNCTION(BlueprintPure, Category = "Foe") ELGFoeState GetFoeState() const { return State; }
	// a body taller than 3.3 m (a hero body is tall at a smaller actor scale) or scaled past 1.5x
	bool IsGiant() const;
	// its height in cm (the body's bounds)
	float BodyHeight() const;
	// a boss's phase (2 below half health; UE-2: the music's drums join)
	int32 GetPhase() const { return Phase; }
	// Book Two: a chapter can name a foe and make it a boss ("name", "boss" in a spawn)
	FText NameOverride;
	bool bBossOverride = false;
	// a foe whose own last scene follows his death (the Raincaller Captain and LS_B2C1_End) keeps his whole finish
	// through it and his body is held, as a boss's (SceneQuiets, TickFinish's scene hold), without the rest of a boss's
	// rules (his fight, his bar, the camera's and the bots' boss handling)
	bool bLastSceneOverride = false;
	bool HoldsForScene() const { return IsBoss() || bLastSceneOverride; }
	// (the drake's knight burned away while the lens turned to the drake: "a man who is suddenly gone"): his body
	// lies where it fell, with no finish, until its fight takes it away (TakeBodyAway), unseen. Once it is down nothing of
	// it blocks a body or the lens
	// (LieClip: a get-up clip of his own; played backwards it is his fall and ends lying flat, LGAnim::PlayDeathBack)
	void LieUntilTaken(FName Clip = NAME_None) { bBodyLies = true; LieClip = Clip; }
	bool BodyLies() const { return bBodyLies && !bCorpseGone; }
	void TakeBodyAway();
	// the boss whose fight this is has fallen: a foe still standing falls with him
	void FallWithBoss();
	// (LGCore/LGFoeNet.h): nobody can get to him and he can't get to anybody: he counts as beaten
	void CountAsBeaten();
	// and here he stands again, beside the fight and out of the lens's view, climbing out of the ground. False: he does not fit there
	bool ComeBackAt(const FVector& To);
	// he comes into a fight that is on: he goes for Arin from however far (by himself he wakes only within 17 m)
	void Rouse() { if (State == ELGFoeState::Idle) State = ELGFoeState::Chase; }
	// where he first stood (LGCore::FoeNet::Astray), and how often in a row there was no ground for him near Arin
	FVector GetHome() const { return bHome ? Home : GetActorLocation(); }
	int32 NetMissed = 0;
	// something is happening to him: struck a moment ago, held, thrown, frozen, rising or under the ice
	bool IsBusy() const { return SinceStruck < 1.f || bAir || RiseLeft > 0.f || FrozenLeft > 0.f || SubmergeLeft > 0.f || State == ELGFoeState::Held || State == ELGFoeState::Finished; }
	// (LGCore/LGFoeFall.h): somebody sets him down elsewhere: the way down there is no fall of his
	void ForgetFall() { FallWatch.Forget(); FallDoom = -1.f; }
	// a look of its own from Bosses.json in place of its kind's (set before it finishes spawning:
	// ALGGameMode::SpawnFoe's LookKey; the dragon fight's knight, "a later boss")
	FString LookOverride;
	UFUNCTION(BlueprintPure, Category = "Foe") bool IsBoss() const { return bBossOverride || Kind == ELGFoeKind::Veyr || Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden; }
	// (LGFoes.cpp): the new kinds' bodies, attacks and weak points
	// Tether Pull hooked this foe: true if its kind took the hook (a boss's weak point, a shield or lantern torn away)
	bool OnTetherHooked(class ALGCharacter* By);
	// the Drowned climb out of the ice: spawned under it, they rise over 1.4 s before they move
	// (InTaller: the size he is given right after it; he comes from as much deeper)
	void RiseFromBelow(float InTaller = 1.f);
	// QA / HUD: Mardun's chest link shows / the Thornwarden's tail shows (the window for Tether Pull)
	bool IsExposed() const { return ExposedLeft > 0.f; }
	// (LGCore/LGThornFight.h): the Thornwarden raging after a pull (the bot does not burn into it)
	bool IsRaging() const { return FuryLeft > 0.f; }
	bool HasShield() const { return bShield; }
	void SplitShield(); // part 12: a boat goes through it (LGHaulRuntime.cpp)
	// round 14: what a blow from Arin sounds like on this foe: flesh, armor, ice, wood or shield (LGFoes.cpp)
	FName HitMaterial(const struct FLGHit& Hit) const;
	// its steps
	LGFootsteps::FState FootState;
	UFUNCTION(BlueprintPure, Category = "Foe") bool IsDead() const;
	// (Drumback capture: the drummer died on the frame the freeing scene cut in and his finish flame burned beside
	// the old woman): a scene starting quiets a dead regular foe's finish (LGCore::FoeFinish::SceneQuiets; never a boss's)
	void CutFinishFx();
	UFUNCTION(BlueprintPure, Category = "Foe") bool IsPressing() const { return State == ELGFoeState::Windup || State == ELGFoeState::Strike; }
	UFUNCTION(BlueprintPure, Category = "Foe") bool IsAirborne() const { return bAir; }
	UFUNCTION(BlueprintPure, Category = "Foe") float GetHealthFraction() const;
	UFUNCTION(BlueprintPure, Category = "Foe") FText GetDisplayName() const;
	int32 GetFoeId() const { return FoeId; }
	float GetIdleTime() const { return IdleTime; }
	float GetStateTimer() const { return Timer; }
	int32 GetSwings() const { return Swings; }
	float GetAttackTime() const { return AttackTime; }
	// the boss blow winding up or striking (slam, sweep, wave...; none between)
	FName GetKindAttack() const { return KindAttack; }
	// seconds since this wind-up began (0 in any other state); Godslayer's second melee foe waits on it
	float GetWindupElapsed() const { return State == ELGFoeState::Windup ? WindupElapsed : 0.f; }
	bool IsHeavySwing() const { return bHeavy; }
	// (LGCore/LGVeyr.h, LGVeyrFight.cpp; lg.R39Veyr, -devR39Veyr=0|1): Veyr in three phases. The phase he is in,
	// the attack his wind-up builds to (QA, the bot: a feint's false flare, the red sweep, the howl), and a retry
	// started at the phase reached (his health and his first attack that phase's)
	static bool VeyrPhased();
	int32 GetVeyrPhase() const { return VeyrState.Phase; }
	// (lg.VeyrFair; LGCore/LGVeyr.h): the switch; and "fair": Story and Warrior with it on, never Godslayer
	static bool VeyrFairOn();
	static bool VeyrFair(const UObject* Ctx);
	// real seconds until his running blow lands (a swing, the leap, the grab); under 0 when none is
	float VeyrBlowIn() const;
	bool IsVeyrTurning() const { return VeyrState.InTurn(); }
	bool IsFeinting() const { return VeyrAttack == static_cast<uint8>(LGCore::VeyrFight::EAttack::Feint) && State == ELGFoeState::Windup; }
	bool IsSweeping() const { return VeyrAttack == static_cast<uint8>(LGCore::VeyrFight::EAttack::Sweep) && (State == ELGFoeState::Windup || State == ELGFoeState::Strike); }
	bool IsHowling() const { return VeyrAttack == static_cast<uint8>(LGCore::VeyrFight::EAttack::Howl) && (State == ELGFoeState::Windup || State == ELGFoeState::Strike); }
	void StartVeyrPhase(int32 InPhase);
	// body extents for the chain sweep, metres
	float GetBodyRadius() const;
	float GetBodyHeight() const;
	float GetDeathTime() const { return DeathTime; }
	// QA: the corpse watch's verdict so far: 1 went down, 2 rose again, 4 never went down, 8 watch done
	int32 GetCorpseWatchFlags() const { return WatchFlags; }
	float GetCorpseWatchLowest() const { return WatchMin; }
	float GetCorpseWatchStand() const { return WatchStand; }
	bool DiedLying() const { return bCorpseLying; }
	// how the corpse went down: 0 clip or lying hold, 1 toppled from a low or leaning pose, and whether the
	// last-resort guarantee had to force it (1 hurried its clip, 2 tipped it over)
	bool DiedToppled() const { return bTopple; }
	int32 GetCorpseForced() const { return CorpseForced; }
	// release AIR-05: a boss's reach grows with its dressed body (1 for a 4 m body or smaller, up to 1.4)
	float BossReachScale() const { return IsBoss() ? FMath::Clamp(GetBodyHeight() / 4.f, 1.f, 1.4f) : 1.f; }
	float GetFeetZ() const;
	ULGHealthComponent* GetHealth() const { return Health; }

	// lg.R36Combat (poise, the Wickeye, the PULL marker) and
	// lg.R36Lights (the foes' tells as emissive glow in place of point lights); -devR36Combat= / -devR36Lights= too
	static bool R36Combat();
	// scenes: the propped dying father, the narration shots, the boss signature shots (lg.R37Scenes, -devR37Scenes=0|1)
	static bool R37Scenes();
	// boss intros (the shot grammar's signature-move shot): the first time each boss of the Book is met, before the
	// fight starts, it shows its signature move for 3 s (no damage, Arin held); the camera guard films it
	bool InSignature() const { return SignatureLeft > 0.f; }
	float SignatureTime() const { return SignatureClock; }
	FName SignatureMove() const;
	// (SK-02: the 0.6 s he stands before it, only when it will be shown: the buttons came up for it and went again)
	bool SignatureComing() const { return bSignatureComing && !bSignatureTried; }
	bool bSignatureComing = false;
	// (a scene played a second time after the fight had begun): a boss whose scene just showed it (a
	// spawn's "signature": false) goes straight to the fight; the signature shot after LS_C3_Seal filmed it from the other
	// side of the line, 21.6 m out, and held Arin 3 s
	void SkipSignature() { bSignatureTried = true; }
	static bool BossSeenOn(); // lg.BossSeen (LGBossMovesRuntime.cpp)
	static bool R36Lights();
	// the chapter damage curve and caps, the ranged slot and the
	// threat cap of 2 (lg.R37Combat, -devR37Combat=0|1; needs lg.R36Combat; 0 plays as 1.0.28)
	static bool R37Combat();
	// a blow from From (null: a foe since gone, a regular one) as it lands on Arin: a regular foe's own number
	// scaled by the chapter, then capped at 12% of Arin's maximum health (a boss 25%, unblockable 30%). Amount unchanged
	// with lg.R37Combat 0.
	static float CurveBlow(const UObject* WorldContext, const ALGEnemy* From, float Amount, bool bUnblockable, float ArinMaxHealth);
	// the ranged slot. A Wickeye with its eye, or a Warden with its lantern lit, waits for the ranged slot where
	// its ranged attack reaches (the Wickeye neither backing off nor planted, the Warden 4.5-13 m); closer, it is a melee
	// foe. bReady: loaded (no reload or lantern cooldown left).
	bool WantsRangedSlot(float DistM, bool& bReady) const;
	// (lg.FoeLedge): a ledge or a chasm keeps him from Arin; and he goes round, Way level and of length 1, for a moment
	bool IsWalledOff() const;
	void GoRound(const FVector& Way);
	// its wind-up or strike is a ranged attack (the Wickeye's draw, the Warden's lantern-fire)
	bool IsRangedPressing() const { return IsPressing() && (KindAttack == FName(TEXT("aim")) || KindAttack == FName(TEXT("fire"))); }
	// poise (regular foes only): the HUD's thin bar under the foe bar
	bool HasPoise() const { return R36Combat() && !IsBoss() && !bDummy; }
	float GetPoiseFraction() const { return PoiseState.Fraction(); }
	bool IsPoiseBroken() const { return PoiseState.IsBroken(); }
	int32 GetClanks() const { return Clanks; }
	// the Wickeye (the Hunter kind under lg.R36Combat): the lens burns while it draws, and PULL breaks it
	bool IsWickeye() const { return Kind == ELGFoeKind::Hunter && R36Combat(); }
	bool IsDrawingBow() const { return IsWickeye() && State == ELGFoeState::Windup && KindAttack == FName(TEXT("aim")); }
	bool IsLensOpen() const { return IsDrawingBow() && !bEyeBroken; }
	bool IsEyeBroken() const { return bEyeBroken; }
	FVector GetLensLocation() const;
	// what PULL would take on this foe right now: an open weak point (a boss's glow, a lens, a raised lantern)
	bool HasOpenWeakPoint() const;
	FVector GetWeakPointLocation() const;
	// dazzled by a freed sight bursting out of a lens nearby
	void Dazzle(float Seconds);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Foe") ELGFoeKind Kind = ELGFoeKind::Raider;
	// the kind's entry in Content/Data/Bosses.json (empty: none) and its dressed look
	FString LookKey() const;
	class ULGBossLook* GetLook() const { return Look; }

protected:
	void ApplyBodyBudget();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;

private:
	ALGCharacter* Arin() const;
	TWeakObjectPtr<class ALGDrumback> GuardMount;
	void TickChase(float Dt, float Dist, const FVector& ToArin);
	void TickStrike(float Dt, float Dist);
	void React(const FLGHit& Hit, bool bInterrupted, const FVector& Dir);
	void Shove(const FVector& Dir, float SpeedMs);
	void EnterAir(float VerticalSpeed);
	void Die(const FLGHit& Hit, const FVector& Dir);
	// a death without a blow: the boss he fought for fell, a chasm, the net under a beat
	void DieUnstruck(const TCHAR* MoveId);
	// (LGCore/LGFoeFall.h, lg.FoeFall): the ground he last stood on, and a fall into the depth under it is his death.
	// True when he died of it now. FallEdge: where he stood (his orbs lie there); FallDoom: seconds until one who landed deep is dead
	bool WatchFall(float Dt);
	bool FallsCount() const;
	LGCore::FoeFall::EFoot Foot() const;
	void DieOfFall(const TCHAR* How);
	LGCore::FoeFall::Watch FallWatch;
	FVector FallEdge = FVector::ZeroVector, Home = FVector::ZeroVector;
	float FallDoom = -1.f, FallUnder = 0.f;
	bool bFallDeath = false, bHome = false;
	void SetState(ELGFoeState NewState, float Duration = 0.f);
	void ApplyKnockback(float Dt);

	UPROPERTY(VisibleAnywhere, Category = "Foe") TObjectPtr<ULGHealthComponent> Health;
	UPROPERTY(Transient) TObjectPtr<class ULGBossLook> Look;
	// the hidden Game Animation Sample mannequin whose motion matching the body retargets (LGMotion.h)
	UPROPERTY(VisibleAnywhere, Category = "Foe") TObjectPtr<USkeletalMeshComponent> BodyDriver;
	// down / getting up on the driver's get-up capture
	bool bDriverGetup = false;
	bool bHeldSlam = false;
	UPROPERTY(VisibleAnywhere, Category = "Foe") TObjectPtr<UStaticMeshComponent> Weapon;
	// the Ashbound lantern (AddLantern); its light goes out when the bearer dies
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> LanternLight;
	// the lantern's flame as emissive only (lg.R36Lights): its glow follows what the light's intensity did
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LanternFlame;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LanternMid;
	void SetLanternGlow(float Candelas);
	FVector LanternAt() const;
	UPROPERTY(EditAnywhere, Category = "Foe") float LanternCandelas = 1.1f;
	void AddLantern();
	// (LGFoes.cpp)
	void SetupKind();
	// true if the kind ran its own brain this tick (the rest of Tick is skipped)
	bool TickKind(float Dt, float Dist, const FVector& ToArin);
	// a kind's own attack in place of the plain strike (false: the plain strike)
	bool StartKindAttack(float Dist);
	void TickKindStrike(float Dt, float Dist);
	float ScaleIncoming(const struct FLGHit& Hit, float Amount);
	void ThornLine(const FVector& From, const FVector& To);
	void ThrowFire();
	void SetTell(float Intensity, const FLinearColor& Color);
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> TellLight;
	// the tell as a soft additive glow round the chest (lg.R36Lights) in place of the point light
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TellGlow;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> TellMid;
	FLinearColor TellColor = FLinearColor::White;
	// poise (LGCore/LGPoise.h)
	LGCore::Poise PoiseState;
	int32 Clanks = 0;
	// the Wickeye
	bool TickWickeye(float Dt, float Dist, const FVector& ToArin);
	void ShowAimLine(int32 PhaseNow);
	void ReleaseBolt();
	void BreakEye(class ALGCharacter* By, const TCHAR* How);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LensMid;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> AimStrips;
	FVector AimDir = FVector::ForwardVector;
	float DrawClock = -1.f, ReloadLeft = 0.f, Retreated = 0.f, DazzleLeft = 0.f;
	int32 AimPhaseShown = -1;
	bool bEyeBroken = false;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Shield;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Extras;
	FName KindAttack;           // what the wind-up is building to: "grab", "spray", "fire", "bash", "thorns", "slam", "wave", "sweep"
	float RiseUp = 200.f; // cm he comes up as he rises
	float RiseLeft = 0.f, ExposedLeft = 0.f, FrozenLeft = 0.f, BurnedLeft = 0.f, RegrowDebt = 0.f, Cooldown = 0.f, SubmergeLeft = 0.f;
	bool bMardunFaceSet = false; // Wave 2: his face morphs are set (cleared once when they stop)
	int32 Hooks = 0, ShieldHits = 0, BurnStacks = 0;
	// Mardun's freeze is a struggle (LGCore/LGBossStage.h): its clock and the body's rest offset
	float FreezeT = 0.f;
	FVector FreezeMeshBase = FVector::ZeroVector;
	// where a boss with a ring of his own first stood: he drops back toward it, never off it
	FVector BossHome = FVector::ZeroVector;
	float FuryLeft = 0.f;
	bool bShield = false, bLanternLit = false;
	bool bLastLantern = false, bLastLanternDone = false;   // a story Warden's last lantern lit (LGCore::BossStage::LastLanternAt)
	void BreakLastLantern(const TCHAR* How);
	FVector ThornFrom = FVector::ZeroVector, ThornTo = FVector::ZeroVector;

	ELGFoeState State = ELGFoeState::Idle;
	int32 FoeId = 0;
	float Timer = 0.9f, AttackTime = 0.f, IdleTime = 0.f, PoiseTimer = 0.f, WindupDuration = 0.95f, RecoverDuration = 1.05f;
	float WindupElapsed = 0.f; // reset by SetState(Windup), counted in Tick
	float StrafeTimer = 0.f, Strafe = 0.7f;
	// (148): the chase asked to move last tick (faster than a stand): the ready stance is never played then, and
	// let go if it is playing (TickChase)
	bool bWantsMove = false;
	// blocked by an obstacle while chasing, and the sidestep round it
	float BlockedFor = 0.f, DetourLeft = 0.f, DetourSign = 1.f;
	int32 Swings = 0, ComboLeft = 0, Juggle = 0, Phase = 1;
	int32 StringBlow = 0; // (the blow of the current string, for the FoeString log)
	// 1.0.41: seconds since this foe was last struck, and a guard's strike-back owed
	float SinceStruck = 99.f;
	float ReelFor = 0.f, OutOfReel = 0.f, ShrugLeft = 0.f; // an elite's reel so far, and its armour after shaking one off
	bool bCounter = false;
	bool bPunishing = false; // (this chase tick's punish, for StartKindAttack)
	bool TryDefend(const struct FLGHit& Hit, float Since);
	// (LGCore/LGFoeLedge.h, lg.FoeLedge, LGFoeLedge.cpp): Arin a man's height over him or under him with a wall between them
	LGCore::FoeLedge Ledge;
	void TickLedge(float Dt);
	bool LedgeHolds() const { return Ledge.Holds(); } // (no blow of his begins or lands)
	bool LedgeGround(const FVector& At, float HighZ, float LowZ, float& OutZ, bool bStands = false) const;
	FVector LedgeStand(float Dist, const FVector& U) const; // (m/s)
	bool LeapToArin();
	float AsideLeft = 0.f; // (GoRound)
	FVector AsideWay = FVector::ZeroVector;
	FVector AsideWant() const; // (m/s)
	LGCore::Difficulty::ERole Role() const;
	int32 HitsInRow = 0;
	float EvadeLeft = 0.f;
	FVector DiveWay = FVector::ZeroVector; float DiveFor = 0.f, DiveLeft = 0.f; // DiveAside
	bool bDefended = false;
	float ThinPace() const;
	// the late bosses turn at half health (LGFoes.cpp)
	void OnPhaseTwo();
public:
	// the Warden's hammer finisher (LGHammerRuntime.cpp, LGCore/LGHammer.h): the prompts' inputs from Arin, what
	// the HUD shows (false when no prompt is up), and the damage floor in his third phase
	void FinisherPress();
	void FinisherRelease();
	void FinisherSwipe();
	// (v2: Input is what the hand does, "TAP FAST"; Action the beat, "RESIST"; Fill the mash or the rip, -1 for none;
	// Anchor the world point the prompt stands over: between the two bodies, at the hammer)
	bool FinisherView(FString& Input, FString& Action, FString& Line, float& Left, float& Fill, FVector& Anchor) const;
	bool InFinisher() const { return HammerFinisher.Active() || MardunFinish.Active(); }
	// v3: the finisher's own scene is on (its lens, the HUD stepped back)
	bool InFinisherScene() const { return bV3Scene; }
	float FinisherFloor(float Amount) const;
	LGCore::Hammer::Finisher HammerFinisher;
	bool bQAHealthSet = false;
	// v3: Arin's copy of the hammer asked for once in the fight; Veyr's own still drawn after the swap until Arin's is
	bool bV3HammerWarmed = false, bV3HammerLate = false;
	bool bFinisherSlowed = false;
	// v2: a Rimeshell's shell (LGCore/LGHammer.h Shell): blades and fire glance off, the hammer cracks it
	void MakeShelled();
	bool IsShelled() const { return Shell.Intact(); }
	bool WoreShell() const { return Shell.bWore; }
	LGCore::Hammer::Shell Shell;
	// the shell's answer to a blow: true when the blow is spent on it (a glance); Amount scaled for a chip
	bool ShellTakes(const struct FLGHit& Hit, float& Amount);
	void TintShell();
	TArray<TWeakObjectPtr<class UMaterialInterface>> ShellWas;
private:
	// Veyr's phases (LGVeyrFight.cpp)
	LGCore::VeyrFight::State VeyrState;
	uint8 VeyrAttack = 0;
	bool bVeyrBlowLanded = false;
	float VeyrStandOff = 0.f, VeyrTurnFx = 0.f;
	// DODGE lit before his blows, until Arin has rolled out of three in this try
	LGCore::VeyrFight::DodgeWatch VeyrDodges;
	void TickVeyrDodge();
	float VeyrFrame = 1.f / 30.f; // (real seconds of a picture, smoothed: VeyrBlowIn)
	bool bVeyrFinishTold = false;
#if !UE_BUILD_SHIPPING
	float VeyrNearFor = -1.f;
	bool bVeyrNearLit = false;
	FString VeyrNearWhat;
#endif
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> VeyrMarks;
	// the turn, the howl's drag and the marks on the snow; true while the turn holds him (no other AI this tick)
	bool TickVeyr(float Dt, float Dist);
	bool TickHammerFinisher(float Dt);
	void FinisherBeat(LGCore::Hammer::EEvent E);
	float FinisherShove = 0.f;
	// v3 (lg.HammerFinisherV3, LGHammerV3Runtime.cpp): the paired clips, the two bodies aligned on one line, the scene's own
	// lens, the hands held on the haft
	void TickFinisherV3(class ALGCharacter* A, float Real, float Dt);
	void FinisherBeatV3(LGCore::Hammer::EEvent E);
	void EndFinisherV3(class ALGCharacter* A, bool bWon);
	void HideOwnHammerV3();
	void FinisherCameraV3(class ALGCharacter* A, float Real);
	void FinisherHandsV3(class ALGCharacter* A);
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> V3Cam;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> V3Fill;
	FVector V3VeyrAt = FVector::ZeroVector, V3ArinAt = FVector::ZeroVector, V3Axis = FVector::ForwardVector; // V3Axis: Veyr -> Arin
	// 1.0.43: how far Veyr can be driven back
	// along the line before his capsule meets solid scenery, swept once as the finisher starts; the rip and the throw stop there
	float V3BackRoom = 1.0e6f;
	float V3Warp = 0.f, V3ShakeT = 99.f, V3ShakeAmp = 0.f, V3ShotT = 0.f, V3KillFx = -1.f;
	FVector V3ShakeDir = FVector::ZeroVector, V3CamPos = FVector::ZeroVector, V3CamLook = FVector::ZeroVector;
	float V3CamFov = 50.f, V3Side = 1.f; // V3Side: 1 = the lens on Arin's left (as the clips were staged), -1 = mirrored to his right
	float V3KillTruck = 0.f; // the kill shot's lens moved along the pair's line, cm, to see past whatever stands before his fall
	int32 V3Shot = 0;
	FName V3ArinKey = NAME_None, V3VeyrKey = NAME_None;
	bool bV3Scene = false, bV3CamOn = false, bV3Measured = false;
	// one floor under the pair: Veyr's body carried up or down to Arin's ground through the grapple (cm, world)
	void SetV3Sink(float Cm);
	float V3Sink = 0.f;
	FVector V3MeshAt = FVector::ZeroVector;
	bool bV3MeshAt = false;
	// what Arin stands back by through the beatdown (LGCore::Hammer::PoundPairFix), and the point
	// of his body the beatdown's blows are aimed at (his head as it is drawn)
	float V3PairFix = 0.f;
	FVector V3HeadPoint() const;
public:
	/** QA (-devFinisherFrames): this frame's screenshot, from the scene's tick (true) or from Arin's after it. */
	static void QAFinisherFrame(bool bScene);
private:
	// in reach (or a stand-off long enough for the sweep, or the howl's turn): his next attack; false when none is due
	bool WantsVeyrAttack(float Dist) const;
	void StartVeyrAttack(float Dist);
	// the sweep's and the shockwave's own strike (the plain strike, feint and follow-up use TickStrike)
	bool TickVeyrStrike(float Dt, float Dist);
	// the red marks: an arc 4 m out in front (the sweep) or a ring 5 m round (the shockwave), 0 hides them
	void ShowVeyrMarks(bool bRing, float Glow);
	bool bHit = false, bLunge = false, bHeavy = false, bPunished = false, bAir = false;
	ELGFoePlan Plan = ELGFoePlan::None;
	FVector Knock = FVector::ZeroVector; // shove velocity (cm/s), decays with exp(-12 t)
	FVector Magnet = FVector::ZeroVector;
	float MagnetLeft = 0.f;
	// release: bAir set but the body never left the ground (a zero launch): how long, to run the landing anyway
	float AirGroundedFor = 0.f;
	// grab window, Break gauge, broken time, the gauge's lock after a finisher, the spike bounce
	float OpenLeft = 0.f, Break = 0.f, BrokenLeft = 0.f, BreakLock = 0.f;
	bool bSpiked = false;
	// release AIR-05: the hit volume of a dressed boss, measured once after Dress (0: not measured)
	float CachedBodyH = 0.f, CachedBodyR = 0.f;
	float DeathTime = 0.f;
	// the corpse falls on its death clip (held, LGAnim::PlayDeath),
	// is checked once the clip ends (still near its standing height: it tips over), settles onto the ground, lies a while,
	// then sinks into the snow and is gone
	float DeathClip = 0.f, StandTop = 0.f, CorpseTip = 0.f;
	bool bCorpseChecked = false, bCorpseTips = false, bCorpseGone = false, bCorpseTipsEarly = false, bCorpseHeroBody = false;
	// its tip starts with its finish already under way, a body that landed standing after +2 s: quicker
	bool bCorpseTipsLate = false;
	float BoneTopAboveFeet() const;
	void TickCorpse(float Dt);
	// seconds the corpse was held up by a scene playing over it (it sinks after), and whether one was
	float CorpseHeld = 0.f;
	bool bSceneHold = false;
	bool bBodyLies = false, bBodyLaid = false, bLieClipOn = false;
	FName LieClip;
	// the finish (LGCore/LGFoeFinish): from its death clip's end the body leaves in 1.5 to 3 s, each kind its own
	// way (ash, water, a snuffed flame, withered briars, a boss's own); the bursts spawned so far, the attached ones, the
	// mesh's own scale and place before it, and the settle time it was judged from
	void TickFinish(float Dt, float Settle);
	int32 FinishStyle = -1, FinishSpawned = 0, FinishShotsTaken = 0;
	// a scene started over this dead foe (CutFinishFx): no attached flame, no burn shown
	bool bFinishQuiet = false;
	float FinishSettle = -1.f;
	FVector FinishBaseScale = FVector::OneVector, FinishBaseLoc = FVector::ZeroVector;
	UPROPERTY(Transient) TArray<TObjectPtr<class UNiagaraComponent>> FinishAttached;
public:
	// the perf gate: killed foes gone since the counter was reset, and the longest a killed foe stayed (seconds from its
	// blow to gone; a foe still there counts by how long it has been dead)
	static void ResetCorpseStats();
	// every attack a regular foe or a boss has started (its wind-up), for the chapter bot's attacks-per-minute
	static int32 AttackStarts();
	static TMap<FString, int32>& DefendRejects();
	static void NoteReject(const FString& Why);
	// lg.FoeAggro (1: the pressing foes, LGCore::Difficulty::Aggro*; 0: 1.0.39's pacing, for a before and after)
	static bool Aggro();
	// lg.FoeAggro 2, the unleashed foes (LGCore::Difficulty::Unleashed*): no slots or cap, no circling, each foe on
	// its own clock, combos and delayed swings, a guard against a mashed opener, punishes, the pace rising as the group thins
	static bool Unleashed();
	// blows a regular foe turned aside with its guard, and punishes started (the bot's counts)
	static int32 Guards();
	static int32 Punishes();
	// blows a regular foe rolled or stepped out of, a boss's answers to a long string, and the player's blows that
	// landed (sword, chain, heavy), for the bot's landed / met share
	static int32 Dodges();
	static int32 BossAnswers();
	static int32 Landed();
	// the last ReceiveHit was met (a guard or an evasion): the striker skips its contact effects
	bool WasDefended() const { return bDefended; }
	// before a blow a fight's own scene deals him, that he may not step out of
	void DropGuard() { EvadeLeft = 0.f; HitsInRow = 0; }
	// show-1219 r4 (the drake's knight on foot): a sword, chain or heavy blow struck from further off than this passes him
	// by as a miss: no damage, no reel, and the striker skips its contact effects as for an evasion. 0: off
	void SetStrikeReachCm(float Cm) { StrikeReachCm = Cm; }
	// The drake relay observes health on its next tick; retain the actual
	// contact source so a wall bounce cannot masquerade as a distant sword hit.
	ELGSource GetLastHitSource() const { return LastHitSource; }
	float GetLastHitReachCm() const { return LastHitReachCm; }
	static void CorpseStats(const UWorld* World, int32& OutGone, float& OutMaxSeconds, int32& OutOverLimit);
private:
	// killed where it lay (no standing death clip: the held get-up frame, rewound if it was partway up, then
	// frozen); UprightTop is the body's own standing height, measured while it stands
	bool bCorpseLying = false, bCorpseFreezeNext = false, bCorpseFix = true, bDiedHeld = false;
	// set only around the hammer finisher's killing hit (EndFinisherV3): the body dies in the finisher's last pose
	bool bDiesInFinisherPose = false;
	float CorpseRewind = 0.f, CorpseRewindFrom = 0.f, UprightTop = 0.f, UprightProbe = 0.f;
	void FreezeCorpsePose();
	// (lg.CorpseArmFall): a body that dies in the finisher's pose stops posing for good, and an arm left raised
	// falls to the snow about its shoulder over 0.35 s (LGCore/LGFoeFinish ArmFall): the bones are written here from then on
	struct FArmFall
	{
		TArray<int32> Bones;     // the upper arm and every bone under it
		TArray<FTransform> From; // as they were (mesh space)
		FVector Pivot = FVector::ZeroVector, Axis = FVector::ZeroVector;
		float Deg = 0.f;
	};
	TArray<FArmFall> ArmFalls;
	float ArmFallT = -1.f;
	bool bArmFallPlanned = false;
	void TickArmFall(float Dt);
	bool PlanArmFall();
	// (lg.CorpseFix 2, the default): a corpse only goes down.
	// - the reel of the blow before the killing one is kept where it is; a grounded body killed in a pose under 90% of
	//   its height, reeling more than 20 degrees, or partway up a get-up, topples on over from that pose (frozen) to 85
	//   degrees
	// - lying is a body under 35% of its height on the ground (also while the movement briefly reads "falling": a hooked,
	//   hauled body); it is frozen as it lies, no capture run back and no lying frame held again
	// - the guarantee: a grounded corpse whose spine or head stays over max(60 cm, 36% of its height) for 0.8 s has its
	//   death clip hurried to its (lying) end; still up 0.6 s later, its pose is frozen and it tips over
	float CoreTopAboveFeet() const;
	void StartTopple(const FVector& Away, bool bPosed = false); // (bPosed: out of a pose of his opening, or a reel in the middle of it: LGFoeBody.cpp)
	void ForceCorpseDown(int32 Level);
	bool bLeanPinned = false, bTopple = false, bForceTip = false, bLieBack = false;
	float PrevLeanEff = 0.f, PrevTwistEff = 0.f, ToppleT = 0.f, ToppleFrom = 0.f, ForceTipT = 0.f, CorpseUpFor = 0.f, CorpseGrounded = 0.f, CorpseThreshold = 60.f;
	FVector PrevLeanDir = FVector::ZeroVector;
	int32 CorpseFixLevel = 2, CorpseForced = 0;
	float CorpseRewindDur = 0.3f, KillTop = 0.f;
	// false: both ways would bury the body (LGCore::FoeFinish::TipSign), TipSign left on the less buried
	bool ChooseTipSign();
	int32 TipSign = 0;
	// every corpse's highest body bone over the ground under it is
	// sampled for 14 s after the kill, on every visible skeletal mesh of the foe (the body and, if it ever shows, the
	// driver); a body that went down and came back up is logged "LGCorpse ROSE", one that never went down "STANDING",
	// with how it was killed and what drove its pose (non-shipping; -devCorpseShots=<dir> also takes frames)
	void WatchCorpse(float Dt);
	float CorpseTop(FString* Who = nullptr) const;
	FString CorpseHow;
	TArray<FVector2f> CorpseTrace;
	float WatchClock = -1.f, WatchStand = 0.f, WatchMin = 1e9f, WatchNext = 0.f;
	int32 WatchFlags = 0, WatchSeq = 0;
	bool bDummy = false, bDummyStill = false;
	float StrikeReachCm = 0.f;
	ELGSource LastHitSource = ELGSource::Sword;
	float LastHitReachCm = 0.f;
	// a struck body flashes hot for a few frames (overlay material)
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> HitFlash;
	float FlashLeft = 0.f;
	// the body reels away from a blow for a few tenths of a second (procedural lean, real time); Lie is the knockdown
	FVector LeanDir = FVector::ZeroVector;
	float LeanDeg = 0.f, TwistDeg = 0.f, LeanTime = 9.f, Lie = 0.f;
	void ApplyBodyRotation();
	// every boss keeps moving and has power moves (LGCore/LGBossMoves.h, LGBossMovesRuntime.cpp); true while a
	// move holds his AI this tick
	bool TickBossMoves(float Dt, float Dist, const FVector& ToArin);
	void StartBossMove(LGCore::BossMoves::EMove M, const FVector& ToArin);
	void EndBossMove();
	bool BossWallBehind() const;
	FVector BossOpenGround(float FarM) const;
	// (LGCore/LGBossLand.h): where a leap aimed at Aim (the ground
	// under the ring) comes down: the nearest spot round it where his whole body stands on one floor, reached clear along
	// the arc, Aim when none stands; whether the movement is walking with no floor under him (BossWedged: the engine's
	// stuck landing on an edge; the feet probe counts those frames of a leap), and BossNoFloor, the same under lg.BossLand
	// (a leap is not over then)
	FVector BossLandingFor(const FVector& Aim);
	bool BossWedged() const;
	bool BossNoFloor() const;
	// the ring of marks on the ground (Glow 0 hides it); r2: in a colour (red: get out; amber: parry it), on an arc only
	// (ArcHalfDeg either side of ArcYaw: his front, where his blow lands)
	void ShowBossRing(const FVector& Centre, float RadiusM, float Glow, const FLinearColor& Color = FLinearColor(1.f, 0.12f, 0.04f), float ArcYaw = 0.f, float ArcHalfDeg = 180.f);
	// the same marks laid in a line From-To (the wave's path down the ice)
	void ShowBossLine(const FVector& From, const FVector& To, float Glow, const FLinearColor& Color, float HalfWidthM = 0.f);
	void LogBossSummary(const TCHAR* Why);
	LGCore::BossMoves::State BossMovesState;
	LGCore::BossMoves::Profile BossProfile;
	LGCore::BossMoves::EMove BossMove = LGCore::BossMoves::EMove::None;
	float BossMoveWait = 0.f; // (rule 1: his leap's or grab's tell is this much longer, so that no third blow lands with it)
	float BossMoveT = 0.f, BossWallProbe = 0.f, BossCircleLeft = 0.f, BossCircleSign = 1.f;
	FVector BossMoveFrom = FVector::ZeroVector, BossMoveTo = FVector::ZeroVector;
	uint8 BossMoveStep = 0;
	bool bBossProfileSet = false, bBossWall = false, bBossSummaryLogged = false, bBossCued = false, bBossMustEscape = false;
	// (this leap's landing already moved to where he stands, BossLandingFor)
	bool bBossLandPicked = false;
	FName BossArinMove = NAME_None;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BossRing;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> BossRingMid; // (one glow for all its marks)
	LGCore::FoeBrain::MarkState BossMarks;
	// the marks laid (or only slid, or only lit): Place gives mark K its spot and its yaw
	void LayBossMarks(const LGCore::FoeBrain::MarkPlace& Now, float Glow, const FLinearColor& Color, const FVector& Scale, float FloorZ, TFunctionRef<FVector(int32, float&)> Place);
	// rule 8: the ring where a Warden's lob comes down: his own ten marks, made one a frame before his first throw
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LobRing;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LobRingMid;
	void MakeLobMark();
public:
	// a blow landed on this boss (counted for the no-cornering rule)
	void NoteBossStruck();
	bool InBossMove() const { return BossMove != LGCore::BossMoves::EMove::None; }
	// seconds until a boss grab's catch (its blue tell, then the lunge), -1 when no grab is coming (the bot's roll; r2)
	float GrabCatchIn() const
	{
		if (BossMove != LGCore::BossMoves::EMove::Grab || BossMoveStep > 1) return -1.f;
		return BossMoveStep == 0 ? LGCore::BossMoves::GrabTell + BossMoveWait - BossMoveT + LGCore::BossMoves::GrabLunge : LGCore::BossMoves::GrabLunge - BossMoveT;
	}
	// the Drowned King's fight (LGCore/LGMardunFight.h; LGFoes.cpp, LGMardunRuntime.cpp): the dive, the
	// prompted beatdown that ends him (it takes the finisher's inputs and HUD, InFinisher), and the probe a bot fight logs
	LGCore::MardunFight::Finish MardunFinish;
	LGCore::MardunFight::Dive MardunDive;
	LGCore::MardunFight::Probe MardunProbe;
	// (LGCore/LGThornFight.h): the Thornwarden's fight, counted for its summary and gate; the health line's last tenth
	LGCore::ThornFight::Probe ThornProbe;
	int32 ThornHealthStep = -1;
	bool bThornCapsLogged = false;
	bool bThornRolled = false; // Arin rolled in this blow's tell's last RollCountsS (it misses him)
	// the bared tail's record (logged when it closes unpulled), what is left of the gap after its grab (the rage never
	// cuts it), and when the blade and rage hints last showed
	LGCore::ThornFight::Tail ThornTail;
	float ThornCutSince = 0.f; // what blades dealt it since its last tail, once the help after a defeat has begun
	void ThornOpenTail(bool bBlade);
	void ThornUnravel(ALGCharacter* By, bool bBlade);
	float ThornAfterGrabLeft = 0.f, ThornBladeHintAt = -99.f, ThornRageHintAt = -99.f;
	void ThornHitArin(class ALGCharacter* A, float Damage, bool bUnblockable);
	void LogThornSummary(const TCHAR* Why);
	bool InMardunDive() const { return MardunDive.Active(); }
	// r2: his anchor stuck after the slam, or reeling from a parry: blows take MardunFight::TakesOpen
	bool IsMardunOpen() const { return MardunOpenLeft > 0.f; }
	// r2 QA: the fight's summary now (the kiting bot ends its run with it)
	void LogMardunSummaryNow(const TCHAR* Why) { LogMardunSummary(Why); }
	// where a body of this capsule stands on the ground at At (At unchanged when no ground is found under it): every
	// return from under the ice or out of sight goes through it, so no boss comes back inside the floor or over it
	FVector GroundedAt(const FVector& At, bool* bFound = nullptr) const;
	// gone from sight and touch (bHide) or back: no falling while gone (a capsule with no collision in walking mode fell
	// through the floor for as long as it was gone and came back that far under it)
	void SetGone(bool bHide);
	// the highest less the lowest floor under his footprint (cm; 1e4 off the ground)
	float FloorSpreadCm(const FVector& At) const;
	// QA: the feet over the floor (cm; negative under it), the body's sink included
	float FeetOverFloorCm(bool& bNoFloor) const;
	// the sole's height over the higher of the floors under foot_l / foot_r (cm); false when the mesh has
	// no such bones. (a floor is what stops his body and a body can stand on, LGCore/LGFeet.h; bNoFloor
	// also when the feet are over nothing but the sides of what is beside him). (burstfeet: Bare, the measure with
	// no pose, which the old rule's snap reads; Mardun's measure counts a stride's lift, LGCore::Feet::StrideLift)
	bool PlantedFootCm(float& Planted, bool& bNoFloor, float* Spread = nullptr, float* Bare = nullptr) const;
	// the body's drop under its capsule in world cm (the snap, the dive's sink)
	float BodyDropCm() const;
	// the feet traces' query: every character left out, gathered once a second
	const FCollisionQueryParams& FeetQuery() const;
	// the body down to the floor under its feet when the capsule rests on a bump (lg.FeetSnap)
	void TickFeetSnap(float Dt);
	static constexpr float FeetSnapMaxCm = 30.f, FootPropCm = 30.f, FeetAgreeCm = 12.f;
	// (lg.FeetGround): the snap and the feet measure for broken ground (LGCore::Feet::GroundWantCm, a lifted foot's
	// InCm). (1, the default, is Veyr and the Thornwarden only, the two s4's lines were read for; 2: every boss and
	// giant but Mardun, whose fight b13 proved on the rule before it; 3: him too; 0: none)
	bool FeetGroundOn() const;
	// the foot bones' height over the soles in the body's reference pose, as drawn (cm; 0 when it cannot be read)
	float FootAnkleCm() const;
	// how far the body may come down before a knee or a shin goes into what is under it (LGCore::Feet::ShinRoomCm;
	// Drop: the body's drop now; 1e9 with no leg bones or nothing under them)
	float LegRoomCm(float Drop) const; bool BossLegsOn() const; void PlaceLegs(TArray<FTransform>& Pose); // (lg.BossLegs: each foot on its own ground, LGCore/LGLegs.h; PlaceLegs: the body's pose as it is finished, called by its mesh; the members below)
	// lg.MardunFinish: the beatdown at a tenth of his health (0: as 1.0.48)
	static bool MardunFinishOn();
	// lg.MardunFight: the 1.0.49 fight (phases, strings, the burst, the dive, no fleeing); 0 plays him as 1.0.48 (before / after)
	static bool MardunFightOn();
	// the hammer carriers (Veyr, a later boss) swing in strings of 2-3 blows (LGCore/LGFoeStrings.h); 0: 1.0.48's
	static bool FoeStringsOn();
private:
	bool TickMardunFinish();
	void StartMardunFinish();
	void OnMardunFinish(LGCore::MardunFight::EEvent E);
	void MardunFinishCamera(class ALGCharacter* A, float Real);
	void EndMardunFinish(class ALGCharacter* A);
	void TickMardunProbe(float Dt, float DistM);
	void LogMardunSummary(const TCHAR* Why);
	bool TickMardunDive(float Dt);
	void StartMardunDive();
	// r2 (LGCore/LGMardunFight.h): a blow of his on Arin, counted (what it took); the distance (the leap, the wave, the
	// charge; true while it holds him); his rage at half health; the first time a cue shows, its line; Arin rolling
	// through his legs; the difficulty as MardunFight takes it (0 Story, 1 Warrior, 2 Godslayer)
	void MardunHitArin(class ALGCharacter* A, float Amount, bool bUnblockable);
	bool TickMardunPursuit(float Dt, float DistM, const FVector& ToArin);
	void TickMardunR2(float Dt, float DistM);
	void MardunRage();
	void MardunCue(int32 Bit, const TCHAR* Line);
	// r2, teaching the hook: the plain line (on a blow before his first hook, or in time), and the PULL button pulsing
	// "HOOK" while the link glows in reach, the first few times (LGCore::MardunFight::HookPromptTimes)
	void MardunHookHint(bool bFire);
	void MardunLightHook(bool bOn);
	bool bMardunHookLit = false;
	int32 MardunDiff() const;
	LGCore::MardunFight::Pursuit MardunPursuit;
	FName MardunForce = NAME_None; // (the blow his pursuit asks StartKindAttack for: the wave)
	float MardunOpenLeft = 0.f;
	float MardunBlowScale = 1.f; // (LGCore::MardunFight::LastStandBlows on his last stand; set as he rises)
	int32 MardunCuesShown = 0;
	bool bMardunRaged = false, bMardunRollThrough = false, bMardunResumeChecked = false;
	int32 MardunAttacks = 0, KindStringLeft = 0;
	float MardunCamKick = 0.f, MardunCamKickT = 1.f, MardunHpPerBlow = 0.f, MardunCamPitch = 0.f;
	FVector MardunMeshBase = FVector::ZeroVector, MardunDiveTo = FVector::ZeroVector, MardunDiveFrom = FVector::ZeroVector, MardunStandFrom = FVector::ZeroVector, MardunCamPos = FVector::ZeroVector, MardunCamLook = FVector::ZeroVector;
	float FeetSnapCm = 0.f;
	mutable FCollisionQueryParams FeetQueryCache;
	mutable double FeetQueryAt = -1e9;
	// what each foot's trace met at the last feet measure (the surface, the foot's place, the sole less the surface,
	// how steep it is there, the foot bone's own height over it, what LGCore::Feet::KindOf makes of it), the foot that
	// set the measure (-1: none, measured under his capsule), and the fight's highest and deepest reading as the
	// summary logs them (whether the trace met anything, and what the pose does to the foot, LGCore::Feet::Lift)
	struct FFootSeen { TWeakObjectPtr<const UPrimitiveComponent> On; FVector At = FVector::ZeroVector; float GapCm = 0.f, NormalZ = 1.f, BoneOverCm = 0.f, LiftCm = 0.f, PoseCm = 0.f, UpCm = 0.f, LeftCm = 0.f; uint8 Kind = 0; bool bHit = false; };
	mutable FFootSeen FootSeen[2];
	mutable int32 FootBy = -1;
	float FeetHighestCm = 0.f, FeetDeepestCm = 0.f;
	FString FeetHighest, FeetDeepest;
	// (the fight's worst runs of frames off the floor, LGCore::Feet::Runs, and their lines, logged after the summary
	// whatever the warnings spent; and what his legs allowed at the last snap, for the lines: 1e9 not measured)
	LGCore::Feet::Runs FeetRuns;
	FString FeetWorst[LGCore::Feet::Runs::Keep];
	mutable float FeetLegRoomCm = 1e9f;
	// (LGCore/LGHem.h): a body that draws no legs (its foot bones in no LOD's active bones: SKM_Hollow, Veyr's and a
	// later boss's) is measured by the hem of its shroud, under lg.QAFeetProbe. HemBones: is this such a body with hem
	// points known (read once a body); HemSee: each point where the pose has it this frame and the ground under it;
	// HemDetail: a logged line's words. Nothing here moves him: a measure only
	bool HemBones() const; void HemSee(LGCore::Hem::Measure& M) const; FString HemDetail(const LGCore::Hem::Measure& M) const; float HemRestCm() const;
	struct FHemSeen { TWeakObjectPtr<const UPrimitiveComponent> On; LGCore::Hem::Seen S; int32 Bone = -1; uint8 Kind = 0; };
	mutable FHemSeen HemSeen[LGCore::Hem::MaxPoints];
	// (veyrsink: the rise HemSee last read for a shroud's body, LGCore::Hem::LiftCm; ALGEnemy's snap sets the body to it)
	// r1049: Mardun's grab is beaten by a roll at any point of his lunge, not only on its last frame (LGBossMovesRuntime.cpp)
	bool bGrabRolled = false;
	mutable float HemLiftWantCm = 0.f;
	mutable TWeakObjectPtr<const UObject> HemAsset; mutable const LGCore::Hem::Body* HemBody = nullptr; mutable bool bHemNoLegs = false; mutable int32 HemLods = 0;
	mutable int32 HemBone[LGCore::Hem::MaxPoints] = { -1, -1, -1, -1, -1, -1 }, HemLocalBone[LGCore::Hem::MaxPoints] = { -1, -1, -1, -1, -1, -1 }; mutable FVector HemLocal[LGCore::Hem::MaxPoints];
	LGCore::Hem::Probe HemProbe; float HemHighestCm = 0.f, HemDeepestCm = 0.f, HemDrawnCm = 0.f; FString HemHighest, HemDeepest, HemDrawn;
	FString FeetDetail() const; bool LegsBones() const; mutable TWeakObjectPtr<const UObject> LegsAsset; mutable int32 LegsBone[6] = { -1, -1, -1, -1, -1, -1 }; mutable float LegsLegCm = 0.f, LegsStraightCm = 0.f; bool bLegsOn = false, bLegsOrdered = false; mutable bool bFeetAsSet = false; float LegsRiseCm[2] = { 0.f, 0.f }, LegsUpCm[2] = { 0.f, 0.f }, LegsMostCm = 0.f; double LegsAt = -1e9; uint64 LegsSaidAt = 0, LegsPassAt = 0, LegsSetAt = 0; int32 LegsFrames = 0, LegsLate = 0; struct FLegSet { bool bHit = false; float GapCm = 0.f, NormalZ = 1.f, ClipCm = 0.f, UpCm = 0.f; }; FLegSet LegsSet[2]; // (the leg bones of the body he wears, thigh, calf, foot, left then right, with its leg's length and hip to ankle in the reference pose at a scale of 1; whether his feet are placed this frame and his mesh has been set to tick after him; each foot's rise as eased and as the pose took it, the fight's largest and how many frames had one; LegsSet: each foot as the pose pass traced and set it on the last frame it ran, which is what the probe reads of a placed foot: its gap at the body's sole, the surface's normal z, the clip's bone over the sole, the rise taken)
	uint64 PlantedFrame = 0;
	float PlantedCached = 0.f;
	bool bPlantedNoFloor = true;
	bool bMardunMeshBase = false, bMardunSummaryLogged = false, bMardunSlowed = false, bMardunCamOn = false, bMardunBroken = false;
	float MardunCamSide = 1.f;
private:
	// the signature-move reveal (TickSignature returns true while it holds the boss's AI)
	bool TickSignature(float Dt);
	float FreePlayS = 0.f; // (LGCore/LGBossSeen.h): his seconds of free play in this fight, the signature shot's own not counted
	float SignatureLeft = 0.f, SignatureClock = 0.f, SignatureSteady = 0.f;
	bool bSignatureTried = false, bSignatureStruck = false;

	// ---------------- how this foe thinks (LGCore/LGFoeBrain.h; the wiring: LGFoeMind.cpp) ----------------
	// lg.FoeRules is the master mask (2047 all, 0 plays as 1.0.49) and every rule has its own switch beside it. Never for the
	// drum yard's guards (GuardMount), a staged foe, or with lg.FoeAggro under 2
public:
	static int32 FoeRules();
	bool Rule(LGCore::FoeBrain::ERule R) const;
	LGCore::FoeBrain::EFoe BrainKind() const;
	LGCore::FoeBrain::EBlow PresentBlow() const;
	bool IsRedBlow() const;
	// what all the foes' thinking costs the time between these two, said in the log every 10 s of a fight
	// ("FoeThink:"); nothing in a store build
	struct LASTGOD_API FThink
	{
#if !UE_BUILD_SHIPPING
		FThink();
		~FThink();
#endif
	};
	// 1: may this foe start its blow now (it books the moment it lands; asked at most once a frame)
	bool AskTurn(bool bRanged) const;
	// (12 frames: a hit-stop, or a moment in which nobody may ask, does not cost it its place)
	bool StillAsks() const { return GFrameCounter - AskFrame <= 12; }
	void HoldAsk() const { if (StillAsks()) AskFrame = GFrameCounter - 1; }
	double LandsAt() const { return LandAt; }
	// 2: how far off the arrow at the screen's edge points at it
	float ArrowReach() const { return Rule(LGCore::FoeBrain::Tells) ? LGCore::FoeBrain::ArrowReachCm(PresentBlow()) : 900.f; }
	// 3: a blow of his met Arin (or his guard)
	void NoteLanded() { bBlowLanded = true; }
	bool InOpening() const { return State == ELGFoeState::Recover && Rule(LGCore::FoeBrain::Openings); }
	bool ShieldWide() const { return InOpening() && !bBlowLanded; }
	// 8: a shooter's eye on Arin, looked at five times a second
	bool HasSight() const;
	void ShowLobRing(const FVector& At);
	void LightLobRing();
	void HideLobRing();
	// 9: a friend's blow met it: a reel, a little damage, never its death. 1: it was hurt
	bool HurtByFriend();

private:
	void MindTick(float Dt, float Dist);
	// his own time (a boss in his last phase runs at 1.3; a hit-stop's 0 is not his pace)
	float MindClock() const { return IsBoss() && CustomTimeDilation > 0.5f ? CustomTimeDilation : 1.f; }
	float ModeWindup(float Duration) const;
	float MindWindup(float Authored, float Old, bool bString);
	float MindRest(float Authored, float Old);
	float RestOf(float Authored, float Old, bool bPerfect) const;              // 3: what it makes of a rest (MindRest, and RestAhead asks it beforehand)
	float RedTellS(float Authored) const;                                      // 2: how long a red wind-up will really be, his own clock
	void MindBlow(bool bRanged, float DistM, LGCore::FoeBrain::EBlow& B, float& Base) const;
	void MindChase(float Dt, float Dist, const FVector& U, FVector& Want);
	bool SpreadOn() const;                                                     // lg.FoeSpread: foes keep apart round Arin (LGCore::FoeBrain::SlideApart, KeepApart)
	void MindTells(float Dt, float Dist);
	void MindMoveTell(float ElapsedS, float TellS, float ContactS);            // 2: a boss's grab and leap, in his own clock's seconds
	void MindGlow(float Elapsed, float Tell, float Contact, bool bRed);        // the glow, and the flash with its spark
	float MindClip(float Tail) const;
	bool MindString(float Dist, float Base, bool bRed);
	float MindClaim(float LeadS);                                              // 1: a blow that does not ask: written into the book; how much later it must land
	void MindCameDown();                                                       // 1: and it landed now
	float MindReachOut(float DistM) const;                                     // 4: how far off the blow it chose may start (0: as 1.0.49)
	void MindMarks(float Glow);                                                // 4: the true mark on the ground
	void MindHabit(float Dt, float Dist);                                      // 6
	bool MindShelter(FVector& Goal) const;                                     // 7: by a living shield, its line to Arin free
	int32 MindInWay() const;                                                   // 8: a friend stands in the bolt's way: the side to step to (0: nobody)
	FVector MindSeek(const FVector& U) const;                                  // 8: which way it walks to see Arin again (a share of its walk)
	void MindFriends(LGCore::FoeBrain::EBlow B);                               // 9
	bool MindChoke(const FLGHit& Hit);                                         // 10
	void StartRush();                                                          // 5
	bool TickRush(float Dt);
	LGCore::FoeBrain::BossPicker Picker;
	LGCore::FoeBrain::RushPath Rush;
	LGCore::FoeBrain::HowlChoke Choke;
	LGCore::FoeBrain::EHabit MyHabit = LGCore::FoeBrain::EHabit::None;
	float RushT = 0.f, RushBlocked = 0.f, RushFx = 0.f, CircleLeft = 0.f, HabitLeft = 0.f, CutLeft = 0.f;
	double FriendAt = -99.0;
	mutable double SightAt = -99.0, SeenAt = -99.0;
	mutable bool bSight = true;
	int32 Lobs = 0;
	FLinearColor MindRestColor = FLinearColor::White;
	bool bRushing = false, bRushStruck = false, bMindMark = false, bAnswerNoted = false, bGuardUp = false;
	bool InPacedFight() const;
	mutable uint64 AskFrame = 0, PacedFrame = 0;
	mutable bool bPacedFight = false, bYardFight = false;                       // (the fight sets its own pace; and it is the drum yard's)
	mutable double AskedAt = -1.0;
	mutable float AskWait = 0.f;
	mutable bool bAskSays = false;
	double LandAt = -1.0;
	float AuthoredWindup = 0.85f, HoldS = 0.f, BlowContact = 0.06f;
	LGCore::FoeBrain::EBlow LastBlow = LGCore::FoeBrain::EBlow::Strike;
	FName NextKind = NAME_None;
	bool bStringBlow = false, bRedBlow = false, bBlowLanded = false, bPerfectRest = false, bFlashed = false, bMindGlow = false, bRedGlowScale = false;

	// ---------------- what his body does with it (LGCore/LGFoePose.h; the wiring: LGFoeBody.cpp) ----------------
	// All of it behind rule 3's switch (lg.FoeOpenings). Whatever has no clip on this body, or in this build, plays as before
	// (ShowPose false, PlaySwing's own way out). A pose never moves him, never keeps a blow waiting, and is gone the moment he
	// is dead, thrown, held or free to walk
	void ShowRest(bool bJustNow = false);                                      // his blow is over, he has just gone into Recover (bJustNow: it came down this very moment, he follows it through first)
	void FallAhead();                                                          // a boss's blow is over and nothing follows it: down out of the swing, before its half second is
	float RestAhead() const;                                                   // the rest that will come behind this strike
	float KindRest() const;                                                    // and what a special blow asks for it, before the mode and rule 3
	bool StringReaches(float Dist) const;                                      // is Arin where a string's next blow would find him
	void GatherSwing(FName Key, float Length, float SwingS);                   // a long tell: first he gathers, and SwingS before the blow counts the swing begins
	void SinkBack(LGCore::FoePose::EMoment M, float LeftS);                    // after a reel or a haul: down again if there is time for it, else his weapon up
	bool RoarNow();                                                            // half his health is gone: he roars, or owes it (false)
	bool ShowPose(LGCore::FoePose::EMoment M, float OwnS = -1.f, float WaitS = 0.f); // it runs with the time he has left, or with its own OwnS seconds (a guard, a roar); WaitS: he follows his blow through first
	void OwePose(LGCore::FoePose::EMoment M) { PoseOwed = M; bPoseRefused = false; } // once his reel is over
	bool GuardBroke();                                                         // a heavy blow through his guard: it falls (true), or he reels and is spent
	bool CanPose(LGCore::FoePose::EMoment M) const;                            // the rule is on, he is his own, and every clip of it is here
	bool HasClips(const LGCore::FoePose::Plan& P) const;
	int32 WayNow(LGCore::FoePose::EMoment M) const;                            // which of his two ways: not the one a foe beside him has just taken
	void TickPose(float Dt);                                                   // every frame, before the state's own time runs
	void StepPose(float DtS, float LeftS);
	void StopPose(float BlendOut = 0.14f);
	void DropPose();                                                           // forgotten, not stopped: a death or another clip has the body
	void RestAgain(float Dt, float MovedCmS);                                  // a stagger nobody gave a pose to, once nothing plays any more
	bool PoseBarred() const;
	bool PoseFits() const;
	bool Resting() const { return PosePlay.bOn && PoseOwn < 0.f; }             // a rest under way: down, getting up, or reeling in the middle of it
	bool PoseLow() const;                                                      // down over his weapon now (not yet getting up, not reeling)
	FVector OnHim(const FVector& Contact) const;                               // where a blow shows on a man on his knees
	bool ToppleLow(const FVector& Away);                                       // killed in a pose: he goes over from it, and head and trunk stay on the ground
	void ToppleStep(float Gone);
	bool PoseTakes(const FLGHit& Hit) const;                                   // this blow only rocks him in it
	bool GuardStands() const { return PosePlay.bOn && PoseIs == LGCore::FoePose::EMoment::Guard && PosePlay.Age < 0.35f; }
	float PoseLeft(float Dt) const;                                            // how long he stays as he is, his own clock
	LGCore::FoePose::EBody PoseBody() const;
	float BlowCountsAt() const;                                                // into the strike, his own clock: TickStrike, TickKindStrike, TickVeyrStrike
	void PlaySwing(FName Key, float Length, float LeadS = -1.f);               // the swing put on its blow (LeadS: until it counts, where no wind-up says so)
	void TickSwing(float Dt);
	mutable TWeakObjectPtr<const UObject> PoseMesh;
	mutable LGCore::FoeBrain::EFoe PoseFoe = LGCore::FoeBrain::EFoe::Raider;
	mutable LGCore::FoePose::EBody PoseWears = LGCore::FoePose::EBody::None;
	LGCore::FoePose::Player PosePlay;
	LGCore::FoePose::Prowl Creeps;
	LGCore::FoePose::LessonPace Paces;
	LGCore::FoePose::EMoment PoseIs = LGCore::FoePose::EMoment::None, PoseOwed = LGCore::FoePose::EMoment::None;
	const LGCore::FoePose::Swing* SwingIs = nullptr;
	const LGCore::FoePose::Swing* SwingWas = nullptr;                          // (the last one: after its blow SwingIs is over)
	const char* PoseBegan = nullptr;                                           // the clip his last pose began with, and when (WayNow)
	double PoseBeganAt = -99.0;
	FName PoseKey, SwingKey, GatherKey;
	FVector PoseAt = FVector::ZeroVector;
	float PoseOwn = -1.f, SwingLead = -1.f, FeetWantCm = 0.f, GatherLength = 0.f, GatherSwingS = 0.f;
	int32 RestNth = 0;                                                         // how many he has shown
	static constexpr float SpinS = 0.25f, SpinDeg = 150.f;                     // Veyr's missed sweep turns his back to Arin (it was one frame)
	float SpinLeft = 0.f;
	LGCore::FoePose::Topple ToppleOver;                                        // (only if bToppleRaised; else 1.0.49's topple)
	FVector ToppleAt = FVector::ZeroVector;                                    // his mesh in the actor's space as he begins to fall
	float ToppleFor = 0.5f, ToppleUp = 0.f;
	bool bSwingBig = false, bSwingHeld = false, bSwingLetGo = false, bFell = false, bRoarOwed = false, bPoseRefused = false, bPoseUpright = false, bPoseRocks = false, bProwls = false, bToppleRaised = false;
};
