// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCameraManager.h"
#include "LGCameraGuard.h"
#include "LGCameraQA.h"
#include "LGLookTour.h"
#include "Misc/Paths.h"
#include "LastGod.h"
#include "LGCharacter.h"
#include "LGLaterOpen.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGFreeLook.h"
#include "LGCameraRig.h"
#include "LGEnemy.h"
#include "LGChapter.h"
#include "LGGameMode.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "LGCore/LGCamSteady.h"
#include "LGCore/LGSceneLens.h"
#include "LGPlayBounds.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// QA (Tools/cam_steady_gate.py): one "CamProbe" line a frame of the final view, its own tilt, the pivot and the
	// capsule (not in Shipping); -devCamProbe on the command line too
	TAutoConsoleVariable<int32> CVarCamProbe(TEXT("lg.CamProbe"), 0,
		TEXT("1.0.49 QA: 1 logs a CamProbe line every frame (the final view's lens and pitch, the control pitch, the arm's pivot, the capsule, on the ground, speed, what moved the view); read by Tools/cam_steady_gate.py"));
	LGCore::CamSteady::V3 MgrV3Of(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector MgrFOf(const LGCore::CamSteady::V3& V) { return FVector(V.X, V.Y, V.Z); }
}

static TAutoConsoleVariable<int32> CVarClimbView(TEXT("lg.ClimbView"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-13): where the ground 8 to 10 m ahead stands over a metre higher, the play view looks no more than 8 degrees down unless the player's finger turned it there (steep steps filled the frame and cut off the guard above). 0: as before"), ECVF_Default);

// SK-13: the ground 8, 9 and 10 m ahead in the view's own direction, against his feet (ground he could stand on, in his sight:
// not a roof over the way, a ledge behind a wall or a cliff's face)
bool ALGCameraManager::ClimbAhead(const ALGCharacter* Arin) const
{
	namespace SL = LGCore::SceneLens;
	const UWorld* W = GetWorld();
	const AController* C = Arin->GetController();
	if (!W || !C) return false;
	const FVector At = Arin->GetActorLocation(), Fwd = FRotator(0.f, C->GetControlRotation().Yaw, 0.f).Vector();
	const float FeetZ = At.Z - Arin->GetSimpleCollisionHalfHeight();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGClimbAhead), false, Arin);
	if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
	float Rise[UE_ARRAY_COUNT(SL::ClimbAheadCm)] = {};
	bool bGround[UE_ARRAY_COUNT(SL::ClimbAheadCm)] = {};
	for (int32 I = 0; I < UE_ARRAY_COUNT(SL::ClimbAheadCm); ++I)
	{
		const FVector P = FVector(At.X, At.Y, FeetZ) + Fwd * SL::ClimbAheadCm[I];
		FHitResult Hit, Eye;
		if (!W->LineTraceSingleByChannel(Hit, P + FVector(0.f, 0.f, SL::ClimbAheadCm[I]), P - FVector(0.f, 0.f, 200.f), ECC_Visibility, Q) || Hit.bStartPenetrating) continue;
		if (Hit.ImpactNormal.Z < SL::ClimbFloorZ || Cast<APawn>(Hit.GetActor())) continue;
		if (W->LineTraceSingleByChannel(Eye, At + FVector(0.f, 0.f, 70.f), Hit.ImpactPoint + FVector(0.f, 0.f, 150.f), ECC_Visibility, Q) && !Cast<APawn>(Eye.GetActor())) continue;
		bGround[I] = true;
		Rise[I] = Hit.ImpactPoint.Z - FeetZ;
	}
	return SL::IsClimb(Rise, bGround, UE_ARRAY_COUNT(SL::ClimbAheadCm));
}

// SK-13: the last view on a steep way up, turned about his chest as the last clamp turns it (the shoulder and the distance
// kept), in front of whatever stands between it and him
bool ALGCameraManager::HoldClimb(const ALGCharacter* Arin, bool bMay, float DeltaTime, FMinimalViewInfo& POV)
{
	namespace SL = LGCore::SceneLens;
	namespace CS = LGCore::CamSteady;
	const AController* C = Arin->GetController();
	bMay = bMay && C && CVarClimbView.GetValueOnGameThread() != 0;
	if (!bMay) { bClimb = false; ClimbLook = ClimbHold = 0.f; }
	else if ((ClimbLook -= DeltaTime) <= 0.f)
	{
		ClimbLook = SL::ClimbLookS;
		bClimb = ClimbAhead(Arin);
	}
	ClimbMix = SL::ClimbMix(ClimbMix, SL::ClimbHolds(ClimbHold, bClimb, DeltaTime), DeltaTime);
	const bool bFinger = GetWorld()->GetTimeSeconds() - Arin->GetLastManualLook() < SL::ClimbFingerS;
	ClimbFloor = SL::ClimbFloor(ClimbFloor, C ? static_cast<float>(FRotator::NormalizeAxis(C->GetControlRotation().Pitch)) : 0.f, bFinger, DeltaTime);
	if (ClimbMix <= 0.f) return false;
	const float Was = FRotator::NormalizeAxis(POV.Rotation.Pitch), Want = SL::ClimbPitch(Was, ClimbFloor, ClimbMix);
	if (Want < Was + 0.01f) return false;
	const float StepZ = Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f;
	const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + StepZ);
	const float Dist = static_cast<float>(FVector::Dist(POV.Location, Focus));
	POV.Location = MgrFOf(CS::TurnAbout(MgrV3Of(POV.Location), MgrV3Of(Focus), POV.Rotation.Yaw, Was, Want, 0.0, Dist));
	POV.Rotation.Pitch = Want;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGClimbLens), false, Arin);
	FHitResult Hit;
	if (LGUE3::SweepLens(GetWorld(), Hit, Focus, POV.Location, ECC_Camera, 12.f, Q) && !Hit.bStartPenetrating)
		POV.Location = Focus + (POV.Location - Focus) * FMath::Max(0.15f, Hit.Time - 0.02f);
	if (++ClimbFrames % 120 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera: a steep way up, the view from %.1f to %.1f degrees (share %.2f, %d frames so far)"), Was, Want, ClimbMix, ClimbFrames);
	return true;
}

ALGPlayerController::ALGPlayerController()
{
	PlayerCameraManagerClass = ALGCameraManager::StaticClass();
}

void ALGCameraManager::DoUpdateCamera(float DeltaTime)
{
	Super::DoUpdateCamera(DeltaTime);
	FMinimalViewInfo POV = GetCameraCacheView();
	bool bChanged = false;
	RawRollMax = FMath::Max(RawRollMax, FMath::Abs(static_cast<float>(FRotator::NormalizeAxis(POV.Rotation.Roll))));
	RawPitchMin = FMath::Min(RawPitchMin, static_cast<float>(FRotator::NormalizeAxis(POV.Rotation.Pitch)));
	// (a scene's own camera, as it was made: the view target not Arin, or Arin in a scene, or a blend running)
	{
		const ALGCharacter* VT = Cast<ALGCharacter>(GetViewTarget());
		if (!VT || VT->IsCinematic() || PendingViewTarget.Target)
		{
			++SceneFrames;
			SceneRollMax = FMath::Max(SceneRollMax, FMath::Abs(static_cast<float>(FRotator::NormalizeAxis(POV.Rotation.Roll))));
			ScenePitchMin = FMath::Min(ScenePitchMin, static_cast<float>(FRotator::NormalizeAxis(POV.Rotation.Pitch)));
		}
	}
	// (no roll, ever: a keyed scene's camera and a blend between two views included; the one exception is a close-up of a
	// face lying on its side, turned upright by the scene camera this frame)
	const bool bRollOk = LGUE3::GSceneRollAllowed && (!Cast<ALGCharacter>(GetViewTarget()) || Cast<ALGCharacter>(GetViewTarget())->IsCinematic());
	LGUE3::GSceneRollAllowed = false;
	if (!bRollOk && !FMath::IsNearlyZero(POV.Rotation.Roll, 0.01f))
	{
		POV.Rotation.Roll = 0.f;
		bChanged = true;
	}
	// in play (Arin's view, no scene, no blend still running from a scene's camera) the pitch band, the lens pulled back
	// along the new view at the same distance from Arin's chest, never raised
	const ALGCharacter* Arin = Cast<ALGCharacter>(GetViewTarget());
	// (a boss alive within 25 m: looked for twice a second)
	// camera5 (LGCore/LGCamSteady.h 17; b31 ch3: after a retry at the Thornwarden's arena the mark of the boss the respawn
	// had destroyed stayed on for 2, 1 and 14 frames, the boss band and the governor's stand-down with it, and the steady
	// gate judged those frames or left them out by where this half second stood): his place moved TeleportCm in a frame, a
	// respawn: looked for again on this frame (a boss's blow that moves him as far finds the boss still there)
	if (Arin && LGUE3::RetryCutOn())
	{
		const FVector At = Arin->GetActorLocation();
		if (bBossLookAt && LGCore::CamSteady::PivotJumped(At.X - BossLookAt.X, At.Y - BossLookAt.Y, At.Z - BossLookAt.Z)) BossLook = 0.f;
		BossLookAt = At;
		bBossLookAt = true;
	}
	else bBossLookAt = false;
	if ((BossLook -= DeltaTime) <= 0.f && Arin)
	{
		BossLook = 0.5f;
		bBossNear = false;
		for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
			if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 2500.f) { bBossNear = true; break; }
	}
	if (Arin && !Arin->IsCinematic() && !PendingViewTarget.Target)
	{
		SceneShake = 0.f; // (a scene's own)
		// (A/B: a BossPitch25.on file in Saved gives a boss fight the play band, to measure the flatter view)
		static const bool bOldBand = FPaths::FileExists(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("BossPitch25.on")));
		// (EYE held or easing back has its own band, in a boss fight too; a look-up's lens stands low and near on
		// purpose, 1.3 m from his chest at the least, so the 1.5 m floor is EYE's 60 cm there)
		const bool bEye = ULGCameraRig::LookUpOn() && Arin->IsFreeLooking();
		const bool bLookUp = ULGCameraRig::LookUpOn() && (bEye || (Arin->GetCameraRig() && Arin->GetCameraRig()->GetLookUpShare() > 0.02f));
		// (phone 168): a giant's own framing keeps its lens and its look up at him (the giant band); the boss band
		// put every one of its views (+1 to +12) at -5 on the line through his chest, and within 4 m the frame's top met Mardun's chest
		const ULGCameraGuard* GF = Cast<ULGCameraGuard>(FindCameraModifierByClass(ULGCameraGuard::StaticClass()));
		// by the drake the band of a giant (further back, a little upward look), before every other band, as
		// the fight was made and tested; EYE and a look-up keep their own
		float DrakeMin = 0.f, DrakeMax = 0.f, DrakeLens = 0.f;
		const bool bDrake = LGDrakeYard::Lens(GetWorld(), Arin->GetActorLocation(), DrakeMin, DrakeMax, DrakeLens) && !bEye && !bLookUp;
		const bool bGiantView = bBossNear && !bOldBand && !bEye && !bLookUp && GF && GF->IsGiantFraming();
		const float Was = FRotator::NormalizeAxis(POV.Rotation.Pitch), Want = bGiantView ? LGCore::ClampGiantViewPitch(Was) : bBossNear && !bOldBand && !bEye ? LGCore::ClampBossViewPitch(Was) : ULGCameraRig::ClampPlayPitch(Was, bEye);
		// (lg.CamSteady: the focus eases through a step with the arm's pivot, ULGCameraRig::GetStepOffsetZ)
		namespace CS = LGCore::CamSteady;
		const bool bSteady = ULGCameraRig::SteadyOn();
		const float StepZ = bSteady && Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f;
		const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + StepZ);
		const float Was2 = static_cast<float>(FVector::Dist(POV.Location, Focus));
		const float Dist = FMath::Clamp(Was2, bLookUp ? 60.f : 150.f, bBossNear && !bEye ? LGCore::BossLensMax : 100000.f);
		// (the EYE tour: the lens under the ground on 134 frames looking up): a look-up's lens stands low and near
		// behind him on purpose, off the line through his chest, so a clamp there turns the view only and keeps the lens
		// where the rig and the guard put it (out to the 60 cm floor along its own line from the chest if nearer); moved
		// back along the clamped view through his chest it went 46 cm down, under his feet
		if (bDrake)
		{
			const float DrakeWant = FMath::Clamp(Was, DrakeMin, DrakeMax), DrakeDist = FMath::Clamp(Was2, 150.f, DrakeLens);
			if (!FMath::IsNearlyEqual(Was, DrakeWant, 0.01f) || !FMath::IsNearlyEqual(Was2, DrakeDist, 1.f))
			{
				POV.Rotation.Pitch = DrakeWant;
				POV.Location = Focus - POV.Rotation.Vector() * DrakeDist;
				bChanged = true;
				if (++FinalClamps % 120 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera: final view clamped from %.1f to %.1f, %.0f to %.0f cm (%d frames so far, the drake's band)"), Was, DrakeWant, Was2, DrakeDist, FinalClamps);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFinalLens), false, Arin);
				FHitResult Hit;
				if (LGUE3::SweepLens(GetWorld(), Hit, Focus, POV.Location, ECC_Camera, 12.f, Q) && !Hit.bStartPenetrating)
					POV.Location = Focus + (POV.Location - Focus) * FMath::Max(0.15f, Hit.Time - 0.02f);
			}
		}
		else if (bGiantView)
		{
			// (the guard's giant lens stays where its search, its sweep from his chest and the r10 push-out put it; only the
			// pitch is held, and a last-clamp line through his chest still held lets go over ClampHoldS)
			if (!FMath::IsNearlyEqual(Was, Want, 0.01f)) { POV.Rotation.Pitch = Want; bChanged = true; }
			if (bSteady && ClampHold > 0.f)
			{
				ClampHold = CS::Mix(ClampHold, false, false, CS::ClampHoldS, CS::ClampHoldS, DeltaTime);
				if (ClampHold > 0.f) { POV.Location = MgrFOf(CS::Lerp(MgrV3Of(POV.Location), CS::OnLine(MgrV3Of(Focus), POV.Rotation.Yaw, FRotator::NormalizeAxis(POV.Rotation.Pitch), Was2), ClampHold)); bChanged = true; }
			}
			if (++GiantViews % 120 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera: giant view kept, pitch %.1f (framing %.1f), lens %.0f cm from his chest (%d frames so far)"), FRotator::NormalizeAxis(POV.Rotation.Pitch), Was, Was2, GiantViews);
		}
		else if (bLookUp && (!FMath::IsNearlyEqual(Was, Want, 0.01f) || Was2 < Dist - 1.f))
		{
			POV.Rotation.Pitch = Want;
			if (Was2 < Dist - 1.f) POV.Location = Focus + (POV.Location - Focus).GetSafeNormal() * Dist;
			bChanged = true;
			if (++FinalClamps % 120 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera: final look-up view clamped from %.1f to %.1f, the lens kept (%d frames so far)"), Was, Want, FinalClamps);
		}
		else if (!bLookUp && (!FMath::IsNearlyEqual(Was, Want, 0.01f) || !FMath::IsNearlyEqual(Was2, Dist, 1.f)))
		{
			POV.Rotation.Pitch = Want;
			// lg.CamSteady (CS::TurnAbout): the lens turns about his chest by the clamp's own angle and is brought to the
			// distance band along its own line (the shoulder kept: nothing jumps the frame the clamp starts), then eases onto
			// the line through his chest over 0.12 s while the clamp holds (the boss band's look). It was put on that line in
			// one frame: in a boss fight the guard's raised view crossed the band's edge and the lens jumped 1.3 m sideways
			if (bSteady)
			{
				ClampHold = CS::Mix(ClampHold, true, false, CS::ClampHoldS, CS::ClampHoldS, DeltaTime);
				const CS::V3 Turned = CS::TurnAbout(MgrV3Of(POV.Location), MgrV3Of(Focus), POV.Rotation.Yaw, Was, Want, bLookUp ? 60.f : 150.f, Dist);
				POV.Location = MgrFOf(CS::Lerp(Turned, CS::OnLine(MgrV3Of(Focus), POV.Rotation.Yaw, Want, Dist), ClampHold));
			}
			else POV.Location = Focus - POV.Rotation.Vector() * Dist;
			bChanged = true;
			if (++FinalClamps % 120 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera: final view clamped from %.1f to %.1f, %.0f to %.0f cm (%d frames so far, boss %d)"), Was, Want, Was2, Dist, FinalClamps, bBossNear ? 1 : 0);
			// (on the way back to the father the view sat behind a cabin's wall and roof): a lens moved
			// here comes in front of whatever stands between it and Arin's chest
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFinalLens), false, Arin);
			FHitResult Hit;
			// (past the see-through props, LGCore/LGCamSteady.h 14)
			if (LGUE3::SweepLens(GetWorld(), Hit, Focus, POV.Location, ECC_Camera, 12.f, Q) && !Hit.bStartPenetrating)
				POV.Location = Focus + (POV.Location - Focus) * FMath::Max(0.15f, Hit.Time - 0.02f);
		}
		else if (bSteady && !bLookUp && ClampHold > 0.f)
		{
			// (and off that line the same way once the clamp has let go)
			ClampHold = CS::Mix(ClampHold, false, false, CS::ClampHoldS, CS::ClampHoldS, DeltaTime);
			if (ClampHold > 0.f)
			{
				POV.Location = MgrFOf(CS::Lerp(MgrV3Of(POV.Location), CS::OnLine(MgrV3Of(Focus), POV.Rotation.Yaw, Was, Was2), ClampHold));
				bChanged = true;
			}
		}
		if (!bSteady || bLookUp) ClampHold = 0.f;
		// (SK-13): and on a steep way up not into the slope (a fight's own views, a lock-on and his own look-up keep theirs)
		const ULGCameraRig* Rig = Arin->GetCameraRig();
		bChanged |= HoldClimb(Arin, !bDrake && !bGiantView && !bBossNear && !bLookUp && Arin->WantsAutoFrame() && !Arin->GetLockTarget() && !Arin->IsInPit() && !Arin->IsFallDying() && !(Rig && Rig->HasOwnShot()), DeltaTime, POV);
	}
	else
	{
		ClimbMix = ClimbHold = 0.f;
		// a scene's camera (or a blend from one): never straight down at the snow, never straight up
		const float Was = FRotator::NormalizeAxis(POV.Rotation.Pitch), Want = LGCore::ClampScenePitch(Was);
		if (!FMath::IsNearlyEqual(Was, Want, 0.01f)) { POV.Rotation.Pitch = Want; bChanged = true; }
		if (SceneShake > 0.f)
		{
			SceneShakeT += DeltaTime;
			const FRotationMatrix Axes(POV.Rotation);
			POV.Location += (Axes.GetUnitAxis(EAxis::Y) * LGCore::Ice::JumpShake(SceneShake, SceneShakeT, 0) + Axes.GetUnitAxis(EAxis::Z) * LGCore::Ice::JumpShake(SceneShake, SceneShakeT, 1)) * LGCore::Ice::JumpShakeCm;
			SceneShake = FMath::Max(0.f, SceneShake - DeltaTime * LGCore::Ice::JumpFades);
			bChanged = true;
		}
	}
	// (LGCore/LGLensNear.h; the 20:9 story audit: on Glasswater's chain swings a cliff face sat right at the lens): in
	// the air no rock within 40 cm of the lens, after every clamp above (the arm, the air view and the clamp's own sweep each
	// stop it a 12 cm ball off a wall)
	ULGCameraGuard* G = Cast<ULGCameraGuard>(FindCameraModifierByClass(ULGCameraGuard::StaticClass()));
	const int32 WallsBefore = G ? G->WallFixes : 0, NearBefore = G ? G->NearFixes : 0;
	if (G && Arin && !PendingViewTarget.Target && !Arin->IsFallDying()) bChanged |= G->KeepOutOfWalls(Arin, POV);
	if (G && Arin && !PendingViewTarget.Target)
		bChanged |= G->KeepNearClear(Arin, DeltaTime, POV, Arin->IsFallDying() || bBossNear || (ULGCameraRig::LookUpOn() && Arin->IsFreeLooking()));
	// every rule's move of
	// the play view eased in and out, at most 4 cm and 1 degree a frame, after every clamp and wall rule above (a lens-in-wall
	// emergency takes their view whole); and a see-through prop the final lens stands in is hidden
	if (G && Arin && !PendingViewTarget.Target)
	{
		const bool bOwnLook = ULGCameraRig::LookUpOn() && (Arin->IsFreeLooking() || (Arin->GetCameraRig() && Arin->GetCameraRig()->GetLookUpShare() > 0.02f));
		bChanged |= G->Govern(Arin, DeltaTime, POV, Arin->IsCinematic() || Arin->IsFallDying() || bBossNear || bOwnLook);
	}
	// (a fall into a pit must be a death): from the moment a fall is decided the lens stays where it was,
	// at the edge, and turns to watch him drop (no roll; never past 80 degrees down) until the fade and the respawn
	if (Arin && Arin->IsFallDying())
	{
		if (!bFallHold) { bFallHold = true; FallHoldAt = POV.Location; ++FallHolds; }
		FRotator Look = (Arin->GetActorLocation() + FVector(0.f, 0.f, 40.f) - FallHoldAt).Rotation();
		Look.Roll = 0.f;
		Look.Pitch = FMath::Clamp(Look.Pitch, -80.0, 30.0);
		POV.Location = FallHoldAt;
		POV.Rotation = Look;
		bChanged = true;
	}
	else bFallHold = false;
	// show-1219 r2: the drake fight's own lens (the duel on foot from the side at shoulder height; a proxy run's seat shot),
	// after every rule above; never over a fall death's hold or a blend from a scene's camera
	if (!bFallHold && !PendingViewTarget.Target)
		if (ALGCharacter* DrakeArin = Cast<ALGCharacter>(GetViewTarget())) bChanged |= LGDrakeYard::View(GetWorld(), DrakeArin, DeltaTime, POV);
	// the buffalo fight's lens the same way (the film's shots, and the one behind him while it charges)
	if (Arin && !bFallHold && !PendingViewTarget.Target)
		if (const ALGDrumback* Mount = ALGDrumback::Find(GetWorld())) bChanged |= Mount->FrameFight(POV);
	if (bChanged) SetCameraCachePOV(POV);
#if !UE_BUILD_SHIPPING
	// Read the rendered view after the final pitch clamp and collision sweep.
	static const bool bDrumAudit = FParse::Param(LGLaunch::Line(), TEXT("devDrumAudit"));
	if (bDrumAudit)
	{
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		const ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
		if (D && D->InCutscene())
		{
			// Include the silent frames between cues and the actual rendered
			// lens, even when an authored shot bypasses camera repair.
			float Nearest = 10000.f;
			auto Measure = [&](const AActor* Person)
			{
				if (!Person || Person->IsHidden()) return;
				if (const USkeletalMeshComponent* Mesh = Person->FindComponentByClass<USkeletalMeshComponent>())
					for (FName Bone : { FName("head"), FName("spine_02"), FName("pelvis"), FName("hand_l"), FName("hand_r") })
						Nearest = FMath::Min(Nearest, float(FVector::Dist(POV.Location, Mesh->GetSocketLocation(Bone))));
			};
			Measure(PCOwner ? PCOwner->GetPawn() : nullptr);
			for (const auto& Person : D->GetCutActors()) Measure(Person.Get());
			UE_LOG(LogLastGod, Log, TEXT("DrumShot,%s,%.1f,%.1f,%.1f,%.2f,%.2f,%.1f"),
				*D->GetCutName(), POV.Location.X, POV.Location.Y, POV.Location.Z, POV.Rotation.Pitch, POV.Rotation.Yaw, Nearest);
		}
		if (D && D->InCutscene() && D->GetCutName() == TEXT("LS_B2C1_Captain"))
		{
			const AActor* Person = D->FindCutPerson(TEXT("The Raincaller Captain"));
			const USkeletalMeshComponent* Mesh = Person ? Person->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
			const FVector L = Mesh ? Mesh->GetSocketLocation(TEXT("hand_l")) : FVector::ZeroVector;
			const FVector R = Mesh ? Mesh->GetSocketLocation(TEXT("hand_r")) : FVector::ZeroVector;
			const FVector Head = Mesh ? Mesh->GetSocketLocation(TEXT("head")) : FVector::ZeroVector;
			UE_LOG(LogLastGod, Log, TEXT("DrumIntro,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f"),
				D->Alive().Num(), Mesh && !Person->IsHidden() ? 1 : 0, D->TitleAlpha(), FVector::Dist(L, R),
				L.Z, R.Z, Head.Z, POV.Location.X, POV.Location.Y, POV.Location.Z);
		}
	}
	if (bDrumAudit && Arin && !Arin->IsCinematic())
		if (const ALGDrumback* Mount = ALGDrumback::Find(GetWorld()); Mount && Mount->GetScene().Phase == LGCore::Drumback::EPhase::ArinThrown)
		{
			int32 Width = 0, Height = 0;
			if (const APlayerController* PC = Cast<APlayerController>(Arin->GetController())) PC->GetViewportSize(Width, Height);
			const float Aspect = Height > 0 ? float(Width) / Height : POV.AspectRatio;
			FVector2D Centre;
			if (!LGUE3::Project(Arin->GetMesh()->GetSocketLocation(TEXT("spine_02")), POV.Location, POV.Rotation, POV.FOV, Aspect, Centre))
				Centre = FVector2D(9, 9);
			UE_LOG(LogLastGod, Log, TEXT("DrumFall,%.3f,%.3f,%.3f"), Mount->GetScene().PhaseT, Centre.X, Centre.Y);
		}
	// QA (lg.CamProbe 1 or -devCamProbe; Tools/cam_steady_gate.py): the final view every frame. l: the lens; p, y: the
	// view's pitch and yaw; cp, cy: the control's (the player's or the bot's own look); r: the arm's pivot (eased through a
	// step); az: the capsule's middle; g: on the ground; v: speed over the ground (cm/s); m: what had a hand in the view this
	// frame: G the guard, R the low-lens rule, C the last clamp, A the arm pulled in by something (something real), W out of a wall, N off
	// rock in the air, E EYE, U the look-up lens, D the player's drag in the last 2.5 s, B a boss near, F a fall death's
	// hold, K a hit's kick or shake, S a scene's camera or a blend from one (not play); camera2: L the level answer holds the
	// lens in along the arm (LGCore/LGCamSteady.h 9), Z the frame-keeping nudge turns the view (12); camera3: V the governor
	// holds the view off the rules' (15), T a see-through prop passed by the arm or hidden at the lens (14); camera4: X the
	// governor took the rules' lens whole (a lens-in-wall emergency); camera6: P round the arm's pull-in, out of a fight, the low-lens
	// rule, the nudge's look down or the head's urgency was held off, its reason not yet 0.35 s old (LGCore/LGCamSteady.h 19). After m=: ac the pitch
	// the spring arm itself used this frame (the view follows it; the bot's look set after the arm ticked shows in cp a
	// frame early), gb why the guard's tests failed (LGCore::CamSteady::EGuardWhy bits, 0 none), hd the arm's lens's
	// distance from his head (cm); camera4: fo what the arm's lag added to the lens's distance from the pivot this frame and
	// the governor took into its eased offset (cm; LGCore/LGCamSteady.h 16); camera7 (LGCore/LGCamSteady.h 20): O the lens stands off
	// the plain view to go round a solid thing, sy, su, sk its turn, raise and pull in; and from the final lens: sc he is covered
	// (head, chest and a side of it behind something drawn; 2: a foe alone), si the lens stands in a solid thing, sh solid things hidden now
	{
		static const bool bProbeArg = FParse::Param(LGLaunch::Line(), TEXT("devCamProbe"));
		if (Arin && (bProbeArg || CVarCamProbe.GetValueOnGameThread() != 0))
		{
			const USpringArmComponent* Arm = Arin->GetSpringArm();
			const UCharacterMovementComponent* Move = Arin->GetCharacterMovement();
			const ULGCameraRig* Rig = Arin->GetCameraRig();
			const FRotator Ctl = Arin->GetControlRotation();
			const FVector Piv = Arm ? Arm->GetComponentLocation() + Arm->TargetOffset : Arin->GetActorLocation();
			const bool bEyeP = ULGCameraRig::LookUpOn() && Arin->IsFreeLooking();
			const bool bUpP = ULGCameraRig::LookUpOn() && Rig && Rig->GetLookUpShare() > 0.02f;
			TCHAR Marks[24];
			int32 NMarks = 0;
			auto Flag = [&](bool bOn, TCHAR Mark) { if (bOn && NMarks < 22) Marks[NMarks++] = Mark; };
			Flag(G && (G->GetGuardMix() > 0.f || G->IsSteering()), TEXT('G'));
			Flag(G && G->GetR9Mix() > 0.f, TEXT('R'));
			Flag(ClampHold > 0.f || FinalClamps != ProbeClamps || (G && G->PitchClamps != ProbeBandClamps), TEXT('C'));
			// (the arm's pull-in that stood once the see-through props were passed)
			Flag(Arm && (G ? G->IsArmPulled(Arm->IsCollisionFixApplied()) : Arm->IsCollisionFixApplied()), TEXT('A'));
			Flag(G && G->WallFixes != WallsBefore, TEXT('W'));
			Flag(G && G->NearFixes != NearBefore, TEXT('N'));
			Flag(bEyeP, TEXT('E'));
			Flag(bUpP, TEXT('U'));
			Flag(GetWorld() && GetWorld()->GetTimeSeconds() - Arin->GetLastManualLook() < 2.5, TEXT('D'));
			Flag(bBossNear, TEXT('B'));
			Flag(Arin->IsFallDying(), TEXT('F'));
			Flag(Rig && Rig->IsKicking(), TEXT('K'));
			Flag(Arin->IsCinematic() || PendingViewTarget.Target != nullptr, TEXT('S'));
			Flag(G && G->IsLevelHeld(), TEXT('L'));
			Flag(G && G->IsNudging(), TEXT('Z'));
			Flag(G && G->IsGoverning(), TEXT('V'));
			Flag(G && G->IsSeeThroughFrame(), TEXT('T'));
			Flag(G && G->IsGovEmergency(), TEXT('X'));
			Flag(G && G->IsPassWaiting(), TEXT('P'));
			Flag(G && G->IsRoundSolid(), TEXT('O'));
			Marks[NMarks] = 0;
			bool bSi = false;
			int32 Sc = 0, Sh = 0;
			if (G) G->SolidCensus(Arin, POV.Location, Sc, bSi, Sh);
			const LGCore::CamSteady::FSolidAt Sa = G ? G->GetSolidAt() : LGCore::CamSteady::FSolidAt();
			ProbeClamps = FinalClamps;
			ProbeBandClamps = G ? G->PitchClamps : 0;
			UE_LOG(LogLastGod, Log, TEXT("CamProbe f=%llu t=%.3f l=%.1f,%.1f,%.1f p=%.2f y=%.2f cp=%.2f cy=%.2f r=%.1f,%.1f,%.1f az=%.1f g=%d v=%.0f m=%s ac=%.2f gb=%d hd=%.0f fo=%.1f sc=%d si=%d sh=%d sy=%.1f su=%.1f sk=%.2f"),
				static_cast<unsigned long long>(GFrameCounter), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, POV.Location.X, POV.Location.Y, POV.Location.Z,
				FRotator::NormalizeAxis(POV.Rotation.Pitch), FRotator::NormalizeAxis(POV.Rotation.Yaw), FRotator::NormalizeAxis(Ctl.Pitch), FRotator::NormalizeAxis(Ctl.Yaw),
				Piv.X, Piv.Y, Piv.Z, Arin->GetActorLocation().Z, Move && Move->IsMovingOnGround() ? 1 : 0, Arin->GetVelocity().Size2D(), NMarks > 0 ? Marks : TEXT("-"),
				FRotator::NormalizeAxis(Arm ? Arm->PreviousDesiredRot.Pitch : Ctl.Pitch), G ? G->GetProbeWhy() : 0, G ? G->GetProbeHeadCm() : 0.f, G ? G->GetFollowCm() : 0.f, Sc, bSi ? 1 : 0, Sh, Sa.Yaw, Sa.Up, Sa.In);
			// (on a line of its own, the gate reads the one above as it is: the boss of the fight behind scenery)
			if (G && G->BossHidden(Arin, POV)) UE_LOG(LogLastGod, Log, TEXT("BossProbe f=%llu hidden"), static_cast<unsigned long long>(GFrameCounter));
			LGCameraQA::Foes(Arin, POV);
		}
	}
#endif
	// the scene gate's start and airborne records, from the view as a player sees it (QA runs only)
	if (G) G->AuditFinal(POV);
	// QA (LGLookTour.h): a look's own lens, and this frame's picture
	if (LGLookTour::Final(this, POV)) SetCameraCachePOV(POV);
}
