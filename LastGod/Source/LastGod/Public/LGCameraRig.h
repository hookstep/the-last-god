// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Over-the-shoulder camera on a SpringArm: low behind Arin's right shoulder so he fills about half the
// frame height left of centre; closer in fights, wider sprinting, pulled in by heavy blows, jolted along each hit by a
// stiff spring, a few millimetres of handheld drift. Locked on, the control yaw turns to frame Arin and the foe and the
// lens slides further right. The SpringArm's probe does the wall collision.
// Runs on real time (hit-stop freezes the actors, not the lens).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGCamSteady.h"
#include "LGCameraRig.generated.h"

class USpringArmComponent;
class UCameraComponent;

UCLASS(ClassGroup = (LastGod), meta = (BlueprintSpawnableComponent))
class LASTGOD_API ULGCameraRig : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGCameraRig();

	void Setup(USpringArmComponent* InArm, UCameraComponent* InCamera, float InCapsuleHalfHeight);

	// An impact: Weight 0-1 (chain ~0.3, heavy ~0.6, finisher 1); Side/Up its direction on screen (-1..1); PullIn 0-1.
	UFUNCTION(BlueprintCallable, Category = "Camera") void Impact(float Weight, float Side = 0.f, float Up = -0.3f, float PullIn = 0.f);
	// Hard landing / Starfall dip.
	UFUNCTION(BlueprintCallable, Category = "Camera") void Landing(float Amount);
	// Screen shake trauma 0-1 (offset grows with its square).
	UFUNCTION(BlueprintCallable, Category = "Camera") void AddTrauma(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Camera") void FovKick(float Degrees);

	UFUNCTION(BlueprintCallable, Category = "Camera") void SetLockTarget(AActor* Target);
	// v2: the hammer finisher's lens: 0 the fight's, 1 a close two-shot (the lens in, the field narrower), 2 the
	// wide low shot of the killing blow
	void SetFinisherShot(int32 Shot) { FinisherShot = Shot; }
	int32 FinisherShot = 0;
	float CloseMix = 0.f, WideMix = 0.f;
	// part 12: while his chain is on a boat the lens stands no nearer than when nobody is about (a foe who comes up brought it a metre
	// in, and his own head hid the boat he has to watch); asked again every frame it is to last
	void KeepBack() { BackFor = 0.15f; }
	float BackFor = 0.f;
	// the shrine's pranam. While he lays his blades down and kneels, the lens leaves his back for his side, a
	// little further out and looking down more, so the kneeling man, both blades on the floor before him and the ember
	// beyond them are one picture (from behind, his own body hid the blades, and a phone showed little of the kneel).
	// FacingYaw: the way he faces, world degrees. Beyond: what he kneels to (the ember), kept in sight if the place
	// allows. The view is the shot's own while it is on: the caller holds the look input (ALGCharacter::SetLookHeld).
	// bCut: off at once, for a picture that is black (the fade back from the film).
	void SetPranamShot(bool bOn, float FacingYaw = 0.f, bool bCut = false, const FVector& Beyond = FVector::ZeroVector);
	bool IsPranamShot() const { return bPranam; }
	// the move takes PranamSeconds (eased in and out) and never turns the view more than PranamMaxTurn degrees (a view
	// further round is cut first); the lens ends PranamYawOff degrees round from behind him, looking PranamPitch down,
	// PranamBackCm further out, about a pivot PranamDropCm lower (he kneels) and PranamAheadCm ahead of him
	static constexpr float PranamSeconds = 0.7f, PranamYawOff = 30.f, PranamPitch = -9.f, PranamBackCm = 40.f, PranamDropCm = 102.f, PranamAheadCm = 80.f, PranamMaxTurn = 75.f, PranamBeyondSlackCm = 320.f;
	// (LGCore/LGDeath.h): the death moment: the lens backs off and rises over Arin (Pull 0..1), the colour drains
	// (Desaturation 0..1) and a vignette closes in (0..1); all three at zero put the camera's look back exactly as it was
	void SetDeath(float PullBack, float Desaturation, float Vignette);
	static constexpr float DeathBackCm = 190.f, DeathRiseCm = 95.f;
	// frames the auto-framing turned the lens (QA)
	int32 AutoFrames = 0;
	float GetShakeScale() const { return ShakeMul; }
	UFUNCTION(BlueprintPure, Category = "Camera") AActor* GetLockTarget() const { return LockTarget.Get(); }
	// how far the lens has come down behind him for a view tilted up (LGCore::FreeLook::LookUp: 0 level or lower,
	// 1 the full look-up), and how far EYE's own lens is in (its band and wider angle, 0..1). The camera guard reads both:
	// in a look-up it moves the lens only along the arm (never turns or lowers the view the player chose)
	float GetLookUpShare() const { return LookUpShare; }
	float GetEyeMix() const { return EyeMix; }
	// lg.LookUp the look-up lens and EYE's band; 0 plays as 1.0.48 did
	static bool LookUpOn();
	// the band a play view's pitch is held in: EYE's while it is on (bEye), else the play band (lg.LookUp 0: 1.0.48's, 25 up)
	static float ClampPlayPitch(float Pitch, bool bEye);
	// lg.CamSteady the play camera holds still while Arin walks (LGCore/LGCamSteady.h: the pivot eased through a
	// step, the guard's late and eased moves, the low-lens rule eased, the arm let go slowly, the last clamp turned about his
	// chest); 0 plays as before (for a before run on the same build)
	static bool SteadyOn();
	// how far the pivot stands off his capsule's height this frame while it eases through a step (cm; 0 on a level floor)
	float GetStepOffsetZ() const { return StepOffsetZ; }
	// a hit's kick or shake still moving the lens (the camera probe leaves those frames out of its flat-walk numbers)
	bool IsKicking() const { return Trauma > 0.02f || KickPos.Size() > 0.005f; }
	// a shot that frames him its own way is on, or easing in or out: the pranam, the cyclone, the finisher, his death
	bool HasOwnShot() const { return PranamMix > 0.01f || SpinMix > 0.05f || CloseMix > 0.01f || WideMix > 0.01f || DeathPull > 0.01f; }

	// in cm and degrees. The FOVs are VERTICAL; the rig converts them to Unreal's horizontal one for the viewport's
	// aspect
	UPROPERTY(EditAnywhere, Category = "Rig") float PivotHeight = 142.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float Shoulder = 72.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float LockShoulder = 70.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float ExploreDistance = 275.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float CombatDistance = 235.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float SprintDistance = 305.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float Fov = 52.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float FovCombat = 50.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float FovSprint = 56.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float CombatRange = 900.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float DefaultPitch = -6.f;
	// loop 25: locked on to a man-sized foe, the lens looks down this much and its pivot rises LockRise cm, so the fight
	// is seen over Arin's shoulder instead of past his back (the looks set them per chapter; the defaults are v0.4's)
	UPROPERTY(EditAnywhere, Category = "Rig") float LockPitch = -8.f;
	UPROPERTY(EditAnywhere, Category = "Rig") float LockRise = 0.f;
	// the lens rolls with a blow's sideways kick (radians of roll per metre of side kick; 0.25 until v0.5) and
	// pushes in on heavies (PullIn: share of the arm the lens travels in)
	UPROPERTY(EditAnywhere, Category = "Rig") float RollKick = 0.25f;
	UPROPERTY(EditAnywhere, Category = "Rig") float PushIn = 0.16f;
	// (lg.R6): a giant boss's fight seen from this pitch (negative looks down; r5 looked up 11 degrees)
	UPROPERTY(EditAnywhere, Category = "Rig") float GiantPitchR6 = -3.f;
	// looking down on a giant's fight (Arin seen over the giant's limbs and the flames at its feet)
	UPROPERTY(EditAnywhere, Category = "Rig") float GiantPitchR7 = -17.f;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	static float Damp(float HalfLife, float Dt) { return 1.f - FMath::Pow(2.f, -Dt / FMath::Max(1e-4f, HalfLife)); }

	UPROPERTY() TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	TWeakObjectPtr<AActor> LockTarget;
	float CapsuleHalfHeight = 96.f;
	// foes the lens is inside or that stand between the lens and Arin are hidden (they filled the frame);
	// each with how long it has been clear (shown again after 0.25 s clear)
	TMap<TWeakObjectPtr<class ALGEnemy>, float> Faded;
	// only the parts the lens hid itself (the hidden motion driver and parts a foe hides on its own stay hidden)
	TMap<TWeakObjectPtr<class ALGEnemy>, TArray<TWeakObjectPtr<USceneComponent>>> FadedParts;
	void UpdateOcclusion(class ALGCharacter* Arin, float Dt);
	// store capture (-devCaptureCam=<deg>, not in Shipping): a 3/4 side lens on Arin and his foe
	void CaptureFrame(class ALGCharacter* Arin, AActor* Target, float Dt);
	float CapMix = 0.f;
	int32 CapSide = 0;
	FVector CapPos = FVector::ZeroVector, CapLook = FVector::ZeroVector;
	// the pranam shot: on, its clock 0..1, how far in (0..1), the view it left and the yaw it turns to, its side
	// (-1: the lens at his right hand, the ember on the right of the picture; 1: mirrored) and how far its pivot stands
	// ahead of him (world)
	bool bPranam = false;
	float PranamT = 0.f, PranamMix = 0.f, PranamFromYaw = 0.f, PranamFromPitch = 0.f, PranamToYaw = 0.f, PranamSide = -1.f;
	FVector PranamAhead = FVector::ZeroVector;
	// the arm length that keeps the lens outside a live giant's body (0: no limit)
	float GiantArmLimit = 0.f;
	float GiantMix = 0.f, GiantScale = 1.f;
	// how far the lens has risen out of the Ember Cyclone's spin circle (0..1)
	float SpinMix = 0.f;
	// (a boss of a man's size near: the lens over Arin's shoulder and back, so he does not cover her)
	float BossMix = 0.f, BossLook = 0.f;
	// (the picture went dark in a pit): in a pit the pivot rises over the rim and the arm shortens, so
	// the lens looks down into it instead of sinking into its wall
	float PitMix = 0.f, PitRoom = 180.f;
	TWeakObjectPtr<class ALGEnemy> NearBoss;
	float ShakeMul = 0.35f, ShakeRead = 0.f;
	// the death moment's pull, and the camera's own saturation and vignette from before it (put back after)
	float DeathPull = 0.f;
	bool bDeathGrade = false, bWasSatOverride = false, bWasVigOverride = false;
	FVector4 WasSaturation = FVector4(1.f, 1.f, 1.f, 1.f);
	float WasVignette = 0.4f;
	float LookUpShare = 0.f, EyeMix = 0.f;
	float Dist = 275.f, CurrentFov = 52.f, Lock = 0.f, Lift = 0.f, Dip = 0.f, Pull = 0.f, Pulled = 0.f, Trauma = 0.f, FovPunch = 0.f;
	double Time = 0.0;
	// impact spring: offset and velocity for side (x), up (y) and pitch
	FVector KickPos = FVector::ZeroVector, KickVel = FVector::ZeroVector;
	// lg.CamSteady: the pivot through a step (LGCore::CamSteady::StepOffset)
	LGCore::CamSteady::FStep Step;
	float StepOffsetZ = 0.f;
	// the share of the lock-on's pivot rise in use (LGCore::CamSteady::LockRiseMix)
	float LockRiseNow = 0.f;
};
