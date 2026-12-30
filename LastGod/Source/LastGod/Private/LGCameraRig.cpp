// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCameraRig.h"
#include "LastGod.h"
#include "LGSave.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGFreeLook.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "LGCameraGuard.h"
#include "LGCharacter.h"
#include "LGLaterOpen.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "EngineUtils.h"
#include "LGEnemy.h"
#include "LGTetherComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Misc/App.h"
#include "LGCore/LGBossStage.h"

namespace
{
	TAutoConsoleVariable<int32> CVarLookUp(TEXT("lg.LookUp"), 1,
		TEXT("1.0.49: 1 the look-up lens (low behind Arin for a view tilted up) and EYE's own band (60 down .. 65 up, a wider lens); 0 plays as 1.0.48 did"));
	TAutoConsoleVariable<int32> CVarCamSteady(TEXT("lg.CamSteady"), 1,
		TEXT("1.0.49: 1 the play camera holds still while Arin walks (LGCore/LGCamSteady.h: steps eased, the guard's moves late and eased, the low-lens rule eased, the arm let go slowly, the last clamp turned about his chest); 0 plays as before"));
}

bool ULGCameraRig::LookUpOn() { return CVarLookUp.GetValueOnGameThread() != 0; }

bool ULGCameraRig::SteadyOn()
{
	// (-devCamSteady=0 on the command line sets it before the first frame; -ExecCmds runs later)
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamSteady="), V)) CVarCamSteady->Set(V, ECVF_SetByCommandline);
	}
	return CVarCamSteady.GetValueOnGameThread() != 0;
}

float ULGCameraRig::ClampPlayPitch(float Pitch, bool bEye)
{
	return LookUpOn() ? LGCore::FreeLook::ClampLookPitch(Pitch, bEye) : FMath::Min(LGCore::ClampViewPitch(Pitch), LGCore::FreeLook::PitchMaxBefore);
}

ULGCameraRig::ULGCameraRig()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void ULGCameraRig::Setup(USpringArmComponent* InArm, UCameraComponent* InCamera, float InCapsuleHalfHeight)
{
	Arm = InArm;
	Camera = InCamera;
	CapsuleHalfHeight = InCapsuleHalfHeight;
	Dist = ExploreDistance;
	CurrentFov = Fov;
}

void ULGCameraRig::Impact(float Weight, float Side, float Up, float PullIn)
{
	// shoved along the blow, springs back within ~0.15 s; heavy blows pull the lens in
	const float S = (0.6f + Weight * 2.2f) * ShakeMul;
	KickVel.X += Side * S;
	KickVel.Y += Up * S * 0.8f;
	KickVel.Z -= Weight * 0.9f;
	Pull = FMath::Max(Pull, PullIn * ShakeMul);
}

void ULGCameraRig::Landing(float Amount)
{
	Dip = FMath::Max(Dip, Amount);
}

void ULGCameraRig::AddTrauma(float Amount)
{
	// (players: "the camera shakes"): Settings > Camera shake scales it, and it never passes the cap
	Trauma = FMath::Clamp(Trauma + Amount * ShakeMul, 0.f, LGCore::TraumaCap);
}

void ULGCameraRig::FovKick(float Degrees)
{
	FovPunch += Degrees * FMath::Max(0.3f, ShakeMul);
}

void ULGCameraRig::SetLockTarget(AActor* Target)
{
	LockTarget = Target;
}

void ULGCameraRig::SetPranamShot(bool bOn, float FacingYaw, bool bCut, const FVector& Beyond)
{
	if (!bOn)
	{
		bPranam = false;
		if (bCut) PranamMix = 0.f;
		return;
	}
	if (bPranam) return;
	const ALGCharacter* Arin = Cast<ALGCharacter>(GetOwner());
	const AController* C = Arin ? Arin->GetController() : nullptr;
	if (!C || !Arm) return;
	const FRotator From = C->GetControlRotation();
	PranamFromPitch = FRotator::NormalizeAxis(From.Pitch);
	// the shot's pivot: at a kneeling man's waist and ahead of him, towards what he kneels to, and the lens low and nearly
	// level behind his shoulder (52 deg vertical lens: he fills half the height on the near side, his blades lie in the
	// middle and the ember stands beyond them in the far upper third; a high lens looked down on his back and lost his legs)
	const FVector Fwd = FRotator(0.f, FacingYaw, 0.f).Vector();
	PranamAhead = Fwd * PranamAheadCm;
	const FVector Feet = Arin->GetActorLocation() - FVector(0.f, 0.f, CapsuleHalfHeight);
	const FVector Pivot = Feet + FVector(0.f, 0.f, PivotHeight - PranamDropCm) + PranamAhead;
	const FVector Chest = Feet + FVector(0.f, 0.f, 70.f), Blades = Feet + Fwd * 75.f + FVector(0.f, 0.f, 8.f);
	const float Len = ExploreDistance + PranamBackCm;
	// his right hand's side at PranamYawOff, unless a wall or a pillar there would push the lens in or stand between the
	// lens and him, his blades or the ember: then his left, then further round or nearer his back on either side. Each
	// place is tried with the boom's own probe and three lines of sight; the first of the best is taken.
	// (the far point is a place, not a body: it may lie inside the plinth it stands on, so anything that stops the line
	// within PranamBeyondSlackCm of it is the thing itself; a pillar by the lens stops it metres short)
	static const float Offs[3] = { PranamYawOff, PranamYawOff + 10.f, PranamYawOff - 8.f };
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPranamLens), false, Arin);
	int32 Best = 0, BestSees = 0;
	float BestScore = -1.f;
	for (int32 i = 0; i < 6; ++i)
	{
		const float Side = i % 2 == 0 ? -1.f : 1.f;
		const FRotator Look(PranamPitch, FacingYaw + Side * Offs[i / 2], 0.f);
		const FVector Lens = Pivot - Look.Vector() * Len;
		FHitResult Hit;
		const bool bBoom = !GetWorld()->SweepSingleByChannel(Hit, Pivot, Lens, FQuat::Identity, Arm->ProbeChannel, FCollisionShape::MakeSphere(Arm->ProbeSize), Q);
		auto Sees = [&](const FVector& P, float Slack)
		{
			FHitResult H;
			return !GetWorld()->LineTraceSingleByChannel(H, Lens, P, ECC_Visibility, Q) || H.Distance > FVector::Dist(Lens, P) - Slack;
		};
		const int32 Seen = (bBoom ? 8 : 0) | (Sees(Chest, 40.f) ? 4 : 0) | (Sees(Blades, 30.f) ? 2 : 0) | (!Beyond.IsZero() && Sees(Beyond, PranamBeyondSlackCm) ? 1 : 0);
		const float Score = Seen - i * 0.01f;
		if (Score > BestScore) { BestScore = Score; Best = i; BestSees = Seen; }
	}
	PranamSide = Best % 2 == 0 ? -1.f : 1.f;
	PranamToYaw = FacingYaw + PranamSide * Offs[Best / 2];
	// a view that was looking the other way is cut round first: the lens never swings more than PranamMaxTurn
	const float Turn = FMath::FindDeltaAngleDegrees(From.Yaw, PranamToYaw);
	PranamFromYaw = FMath::Abs(Turn) > PranamMaxTurn ? PranamToYaw - FMath::Sign(Turn) * PranamMaxTurn : From.Yaw;
	PranamT = 0.f;
	bPranam = true;
	UE_LOG(LogLastGod, Log, TEXT("Pranam shot: facing %.0f, the lens to his %s, %.0f deg round (boom %s, sees him %s, the blades %s, the ember %s), from yaw %.0f%s pitch %.0f"),
		FacingYaw, PranamSide < 0.f ? TEXT("right") : TEXT("left"), Offs[Best / 2], (BestSees & 8) ? TEXT("clear") : TEXT("pushed in"), (BestSees & 4) ? TEXT("yes") : TEXT("no"),
		(BestSees & 2) ? TEXT("yes") : TEXT("no"), (BestSees & 1) ? TEXT("yes") : TEXT("no"), PranamFromYaw, PranamFromYaw != From.Yaw ? TEXT(" (cut round)") : TEXT(""), PranamFromPitch);
}

void ULGCameraRig::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Arm || !Camera) return;
	// real time: hit-stop freezes the actors, never the lens (global slow motion still slows it a little)
	const float Dt = FMath::Min(0.05f, static_cast<float>(FApp::GetDeltaTime()) * FMath::Max(0.5f, UGameplayStatics::GetGlobalTimeDilation(this)));
	Time += Dt;
	ALGCharacter* Arin = Cast<ALGCharacter>(GetOwner());
	if (!Arin) return;
	// Settings > Camera shake (default 35%), read once a second
	if ((ShakeRead -= Dt) <= 0.f)
	{
		ShakeRead = 1.f;
		const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
		const ULGSaveSubsystem* Saves = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
		ShakeMul = LGCore::ShakeScale(Saves && Saves->GetSettings() ? Saves->GetSettings()->CameraShake : LGCore::ShakeDefault);
	}
	UpdateOcclusion(Arin, Dt);

	// lift: the lens rises with 75% of Arin's height above the ground and tilts up to follow him
	// (at most 2.5 m: a far Chainfall zip lifted the lens until the view looked straight down at Arin)
	const float WantLift = FMath::Min(Arin->GetHeightAboveGround(), 250.f);
	Lift += (WantLift - Lift) * Damp(Lift < WantLift ? 0.09f : 0.05f, Dt);
	Dip = FMath::Max(0.f, Dip - Dt * 1.6f);

	AActor* Target = LockTarget.Get();
	// (players:  "lock-on feels slow"): the lock blends in over ~0.1 s (half-life 0.05, was 0.12)
	Lock += ((Target ? 1.f : 0.f) - Lock) * Damp(Target ? 0.05f : 0.12f, Dt);
	const bool bSprint = Arin->IsSprinting(), bCombat = Arin->IsInCombat(CombatRange);
	const float Sep = Target ? FVector::Dist2D(Target->GetActorLocation(), Arin->GetActorLocation()) : 0.f;
	const float Tall = Target ? FMath::Clamp((Target->GetSimpleCollisionHalfHeight() * 2.f - 185.f) / 100.f, 0.f, 1.f) : 0.f;

	// a giant in the fight (a boss over 1.5x Arin's size, within 30 m): the lens backs off and rises so the whole
	// body is in the shot, and turns gently to keep it there (at a human distance only its legs were in frame)
	const ALGEnemy* Giant = nullptr;
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
		if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && It->IsGiant() && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 3000.f) { Giant = *It; break; }
	GiantMix += ((Giant ? 1.f : 0.f) - GiantMix) * Damp(0.45f, Dt);
	// QA (-devCamLog): the control and view rotations, the arm and the giant, twice a second for the first 12 s
	{
		static const bool bLog = FParse::Param(LGLaunch::Line(), TEXT("devCamLog"));
		static float LogT = 0.f, LogNext = 0.f;
		LogT += Dt;
		if (bLog && LogT < 12.f && LogT >= LogNext)
		{
			LogNext = LogT + 0.5f;
			const AController* C = Arin->GetController();
			UE_LOG(LogLastGod, Log, TEXT("CamLog t %.1f control %s view %s arm %.0f (target %.0f) giant %s mix %.2f lock %.2f spin %.2f"), LogT,
				C ? *C->GetControlRotation().ToCompactString() : TEXT("-"), Camera ? *Camera->GetComponentRotation().ToCompactString() : TEXT("-"),
				Arm ? (Arm->GetComponentLocation() - (Camera ? Camera->GetComponentLocation() : FVector::ZeroVector)).Size() : -1.f, Arm ? Arm->TargetArmLength : -1.f,
				Giant ? *Giant->GetName() : TEXT("none"), GiantMix, Lock, SpinMix);
			if (Arm && Camera && (LogT < 1.2f || (Arm->GetComponentLocation() - Camera->GetComponentLocation()).Size() < 20.f))
			{
				TArray<FOverlapResult> Hits;
				GetWorld()->OverlapMultiByChannel(Hits, Arm->GetComponentLocation(), FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(Arm->ProbeSize), FCollisionQueryParams(SCENE_QUERY_STAT(LGCamLog), false, Arin));
				FHitResult H;
				const FVector From = Arm->GetComponentLocation(), To = From - Camera->GetForwardVector() * Arm->TargetArmLength;
				GetWorld()->SweepSingleByChannel(H, From, To, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(Arm->ProbeSize), FCollisionQueryParams(SCENE_QUERY_STAT(LGCamLog), false, Arin));
				{
					TArray<FOverlapResult> Body;
					const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
					GetWorld()->OverlapMultiByChannel(Body, Arin->GetActorLocation(), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius() - 2.f, Cap->GetScaledCapsuleHalfHeight() - 2.f), FCollisionQueryParams(SCENE_QUERY_STAT(LGCamLog), false, Arin));
					for (const FOverlapResult& O : Body) if (O.GetComponent() && O.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block) UE_LOG(LogLastGod, Log, TEXT("CamLog   body inside %s"), O.GetActor() ? *O.GetActor()->GetActorNameOrLabel() : TEXT("-"));
				}
				for (const FOverlapResult& O : Hits) UE_LOG(LogLastGod, Log, TEXT("CamLog   pivot inside %s / %s"), O.GetActor() ? *O.GetActor()->GetActorNameOrLabel() : TEXT("-"), O.GetComponent() ? *O.GetComponent()->GetName() : TEXT("-"));
				UE_LOG(LogLastGod, Log, TEXT("CamLog   sweep back hits %s / %s at %.0f cm (start penetrating %d) pivot %s"), H.GetActor() ? *H.GetActor()->GetName() : TEXT("-"), H.GetComponent() ? *H.GetComponent()->GetName() : TEXT("-"), H.Distance, H.bStartPenetrating ? 1 : 0, *From.ToCompactString());
			}
		}
	}
	// (by its height against a man's ~1.9 m, not its actor scale: a hero body is tall at 1.45x)
	if (Giant) GiantScale = FMath::Max(Giant->GetActorScale3D().X, Giant->BodyHeight() / 190.f);
	float Want = bSprint ? SprintDistance : bCombat ? CombatDistance : ExploreDistance;
	// (exploring, the lens 0.6 m further back, so the brands carried at the hips are in the shot: at 2.75 m the
	// frame's bottom edge cut Arin at the hip and the carried blades hung below it)
	if (!bSprint && !bCombat && LGUE3::R7On()) Want += 60.f;
	// (loop 9 at 190: "Arin a speck"; loop 10 at 140, 40% less locked on: the giant too near to be seen whole)
	// (nearer and higher, looking down on the fight from Arin's side: from 9-11 m out at chest height Arin was a
	// small figure lost among the giant's limbs, flames and smoke in about 7 of 35 Thornwarden samples)
	const bool bR7 = LGUE3::R7On();
	Want += GiantMix * (GiantScale - 1.f) * (bR7 ? 80.f : 165.f) * (1.f - 0.3f * Lock);
	// (and further when it stands over Arin, or the lens ends up inside its body)
	if (Giant) Want += GiantMix * FMath::Clamp(7.f - FVector::Dist2D(Giant->GetActorLocation(), Arin->GetActorLocation()) / 100.f, 0.f, 6.f) * (bR7 ? 30.f : 70.f);
	// a locked foe far off or tall widens the shot; one right on top of Arin eases the lens back so he does not hide it
	Want += Lock * (FMath::Clamp(Sep / 100.f - 2.5f, 0.f, 6.f) * 11.f + Tall * 55.f + (Target ? FMath::Clamp(2.2f - Sep / 100.f, 0.f, 1.f) * 60.f : 0.f));
	if ((BackFor -= Dt) > 0.f) Want = FMath::Max(Want, ExploreDistance + 60.f); // (the lens of quiet play)
	// 1.0.31: in his fight the lens comes no further back than
	// keeps his body at about half the frame height (LGCore::BossStage::FrameArm); the rules above still win when they
	// ask for closer, and his reach keeps it out of his body (MardunMinArm)
	if (Giant && Giant->GetKind() == ELGFoeKind::Mardun && GiantMix > 0.05f)
	{
		namespace BS = LGCore::BossStage;
		const float VFov = 2.f * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Camera ? Camera->FieldOfView : 90.f) * 0.5f) * 9.f / 20.f));
		const float Cap = BS::FrameArm(Giant->BodyHeight(), FVector::Dist2D(Giant->GetActorLocation(), Arin->GetActorLocation()), VFov, BS::MardunFill, BS::MardunMinArm, BS::MardunMaxArm);
		Want = FMath::Lerp(Want, FMath::Min(Want, Cap), GiantMix);
	}
	// by the drake the lens stands further back, the whole animal in the shot
	Want += LGDrakeYard::ArmExtraCm(GetWorld(), Arin->GetActorLocation());
	Dist += (Want - Dist) * Damp(0.22f, Dt);
	Pulled += (Pull - Pulled) * Damp(0.04f, Dt);
	Pull = FMath::Max(0.f, Pull - Dt * 2.4f);
	Arm->TargetArmLength = Dist * (1.f - PushIn * Pulled);
	if (GiantArmLimit > 0.f) Arm->TargetArmLength = FMath::Min(Arm->TargetArmLength, GiantArmLimit);
	// the Ember Cyclone's brands circle 6.5 m out at hand height, so from 2.7 m behind him each chain swept
	// under the lens about four times a second (the left one read as a chain hanging straight down): the lens goes out of
	// the circle: 8.2 m out along a 28-degree downward look (7.2 m back, 3.9 m over the pivot)
	{
		const ULGTetherComponent* Tet = LGUE3::R11On() ? Arin->FindComponentByClass<ULGTetherComponent>() : nullptr;
		const bool bSpinNow = Tet && Tet->IsSpinning() && !Giant;
		SpinMix += ((bSpinNow ? 1.f : 0.f) - SpinMix) * Damp(bSpinNow ? 0.06f : 0.4f, Dt);
		if (SpinMix > 0.001f) Arm->TargetArmLength = FMath::Lerp(Arm->TargetArmLength, FMath::Max(Arm->TargetArmLength, LGUE3::SpinLensArm), SpinMix);
	}
	// v2: the hammer finisher's lens: in close on the two of them from the catch to the strike, then out wide for
	// the killing blow (eased, so a cut never pops)
	CloseMix += ((FinisherShot == 1 ? 1.f : 0.f) - CloseMix) * Damp(0.12f, Dt);
	WideMix += ((FinisherShot == 2 ? 1.f : 0.f) - WideMix) * Damp(0.16f, Dt);
	if (CloseMix > 0.001f) Arm->TargetArmLength = FMath::Lerp(Arm->TargetArmLength, 165.f, CloseMix);
	if (WideMix > 0.001f) Arm->TargetArmLength = FMath::Lerp(Arm->TargetArmLength, 430.f, WideMix);

	// ("Arin covers a later boss" in 9 of 15 frames): a boss of a man's size within 18 m, alive and not a
	// giant: the lens 0.6 m further right (beyond the lock's own slide) and 0.6 m further back, never higher
	BossLook -= Dt;
	if (BossLook <= 0.f)
	{
		BossLook = 0.5f;
		NearBoss = nullptr;
		for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
			if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && It->BodyHeight() < 400.f && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 1800.f) { NearBoss = *It; break; }
	}
	BossMix += ((NearBoss.IsValid() && !Giant ? 1.f : 0.f) - BossMix) * Damp(0.5f, Dt);
	Arm->TargetArmLength += BossMix * 60.f;
	// the death moment backs the lens off (and lifts it below) so his fall is seen whole
	Arm->TargetArmLength += DeathPull * DeathBackCm;
	// the pranam shot stands further out (eased in with its turn; eased back over 0.4 s if it ends in the open)
	if (bPranam) { PranamT = FMath::Min(1.f, PranamT + Dt / PranamSeconds); PranamMix = FMath::SmoothStep(0.f, 1.f, PranamT); }
	else PranamMix = FMath::Max(0.f, PranamMix - Dt / 0.4f);
	Arm->TargetArmLength += PranamMix * PranamBackCm;
	// part 13: over his right shoulder with the pot in the picture (eased by the carry itself)
	const ULGCarry* Carry = ULGCarry::Of(Arin);
	const float CarryMix = Carry ? Carry->CameraMix() : 0.f;
	const FVector CarryAt = Carry ? Carry->CameraPlaceCm() : FVector::ZeroVector;
	if (CarryMix > 0.001f) Arm->TargetArmLength = FMath::Lerp(Arm->TargetArmLength, static_cast<float>(CarryAt.X), CarryMix);
	PitMix += ((Arin->IsInPit() ? 1.f : 0.f) - PitMix) * Damp(0.35f, Dt);
	// (the pivot rises only as far as the air over his head is clear: under a ledge it would start inside the rock)
	if (PitMix > 0.01f)
	{
		FHitResult Up;
		const FVector Head = Arin->GetActorLocation() + FVector(0.f, 0.f, PivotHeight - CapsuleHalfHeight);
		PitRoom = GetWorld()->SweepSingleByChannel(Up, Head, Head + FVector(0.f, 0.f, 180.f), FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), FCollisionQueryParams(SCENE_QUERY_STAT(LGPitLens), false, Arin))
			? FMath::Max(0.f, Up.Distance - 10.f) : 180.f;
	}
	Arm->TargetArmLength *= 1.f - 0.3f * PitMix;
	// locked on, the lens slides further right so the foe stands clear of Arin's shoulder; closer foes slide it more
	const float ShoulderNow = Shoulder + Lock * (LockShoulder + FMath::Clamp(3.2f - Sep / 100.f, 0.f, 1.2f) * 45.f) + BossMix * 60.f;
	const float DipZ = -FMath::Sin(FMath::Min(1.f, Dip) * PI) * 22.f;
	// loop 12: under a giant the pivot rises less and the lens looks up from lower (it towers), and Arin moves aside
	// so he does not stand in front of it (loop 11: "the hero blocks the boss", "the same flat over-the-shoulder angle")
	// (LGCore/LGCamSteady.h 11: in steady play a lock-on's pivot rise eases over its own 0.15 s, not with the lock's
	// 0.05: 11 cm in its first frame was a step the gate counts)
	const float LockLift = Lock * (1.f - GiantMix);
	LockRiseNow = SteadyOn() ? LGCore::CamSteady::LockRiseMix(LockRiseNow, LockLift, Dt) : LockLift;
	Arm->SetRelativeLocation(FVector(0.f, 0.f, PivotHeight - CapsuleHalfHeight + DipZ + GiantMix * (bR7 ? 110.f : 60.f) + LockRiseNow * LockRise + DeathPull * DeathRiseCm + PitMix * PitRoom - PranamMix * PranamDropCm + CarryMix * CarryAt.Z));
	// (the pranam shot has no shoulder: its pivot is lower, for the kneel, and ahead of him, SetPranamShot)
	Arm->SocketOffset = FVector(0.f, FMath::Lerp((ShoulderNow + GiantMix * 150.f) * (1.f - PranamMix), static_cast<float>(CarryAt.Y), CarryMix), 0.f);
	// lg.CamSteady (LGCore/LGCamSteady.h): through a step up or down the pivot eases over 0.1 s instead of moving with
	// the capsule in one frame (the arm's own lag hid it only while nothing touched the arm; the guard's lens and the last
	// clamp's focus took it whole). A slope, a jump and a fall are followed as they are
	if (SteadyOn())
	{
		const UCharacterMovementComponent* Move = Arin->GetCharacterMovement();
		const bool bGround = Move && Move->IsMovingOnGround() && Move->CurrentFloor.bBlockingHit;
		const FVector N = bGround ? FVector(Move->CurrentFloor.HitResult.ImpactNormal) : FVector::UpVector;
		const FVector P = Arin->GetActorLocation();
		StepOffsetZ = LGCore::CamSteady::StepOffset(Step, P.X, P.Y, P.Z, bGround, N.X, N.Y, N.Z, Dt);
	}
	else
	{
		Step = LGCore::CamSteady::FStep();
		StepOffsetZ = 0.f;
	}
	Arm->TargetOffset = FVector(0.f, 0.f, -Lift * 0.25f + StepOffsetZ) + PranamAhead * PranamMix;

	// EYE: while free look is held or easing back, the view is the player's alone: no lock-on pull, no giant
	// framing, no auto-frame, no recenter, no spin pitch (the play pitch band below still holds)
	const bool bFreeLook = Arin->IsFreeLooking();
	// lock-on: turn the view toward the foe (control yaw), slightly down at its chest
	if (bFreeLook) {}
	else if (Target && Lock > 0.05f)
	{
		if (AController* C = Arin->GetController())
		{
			const FVector To = Target->GetActorLocation() - Arin->GetActorLocation();
			FRotator R = C->GetControlRotation();
			const float WantYaw = To.Rotation().Yaw;
			R.Yaw += FMath::FindDeltaAngleDegrees(R.Yaw, WantYaw) * Damp(0.07f, Dt) * Lock;
			// (a giant's fight is seen from a little above, level with his chest, not from under his knees looking
			// up: from below, his arms and body hid Arin in 69 of 80 Thornwarden samples)
			const float WantPitch = FMath::Lerp(LockPitch - Tall * 4.f, (bR7 ? GiantPitchR7 : LGUE3::R6On() ? GiantPitchR6 : 11.f), GiantMix);
			R.Pitch += FMath::FindDeltaAngleDegrees(R.Pitch, WantPitch) * Damp(0.25f, Dt) * Lock;
			C->SetControlRotation(R);
		}
	}

	else if (Giant && GiantMix > 0.05f)
	{
		if (AController* C = Arin->GetController())
		{
			// unlocked: past 12 degrees off the giant, nearly as firm as a lock (a lagging lens ends up inside its body)
			const FVector To = Giant->GetActorLocation() - Arin->GetActorLocation();
			FRotator R = C->GetControlRotation();
			const float Off = FMath::FindDeltaAngleDegrees(R.Yaw, To.Rotation().Yaw);
			if (FMath::Abs(Off) > 12.f) R.Yaw += (Off - FMath::Sign(Off) * 12.f) * Damp(0.18f, Dt) * GiantMix;
			R.Pitch += FMath::FindDeltaAngleDegrees(R.Pitch, (bR7 ? GiantPitchR7 : LGUE3::R6On() ? GiantPitchR6 : 11.f)) * Damp(0.6f, Dt) * GiantMix;
			C->SetControlRotation(R);
		}
	}

	// (players:  turning the view by dragging in a fight was clumsy): on a phone, unlocked and in a fight, the
	// lens turns toward the nearest foe once it is more than 35 degrees off the middle of the view, 1.5 s after the
	// player last turned it by hand (Settings > Controls > Auto camera)
	else if (Arin->WantsAutoFrame() && bCombat)
	{
		AController* C = Arin->GetController();
		const ALGEnemy* Near = Arin->NearestFoe(CombatRange);
		if (C && Near && !Near->IsDummy())
		{
			FRotator R = C->GetControlRotation();
			const float Off = FMath::FindDeltaAngleDegrees(R.Yaw, (Near->GetActorLocation() - Arin->GetActorLocation()).Rotation().Yaw);
			const float Turn = LGCore::AutoFrameTurn(Off, GetWorld()->GetTimeSeconds() - Arin->GetLastManualLook(), Dt);
			if (Turn != 0.f)
			{
				R.Yaw += Turn;
				C->SetControlRotation(R);
				++AutoFrames;
			}
		}
	}

	// the vertical look's own auto-recenter: a view the thumb left above or below the comfortable band eases back into
	// it 2.5 s after the last drag (LGCore::PitchRecenter); a player who turned the camera off Auto keeps what they set.
	// (lg.CamSteady, LGCore::CamSteady::RecenterNow: only while he moves; a view tilted up while he stands stays)
	if (Arin->WantsAutoFrame() && !Arin->IsCinematic() && !bFreeLook && (!SteadyOn() || LGCore::CamSteady::RecenterNow(Arin->GetVelocity().Size2D())))
		if (AController* C = Arin->GetController())
		{
			FRotator R = C->GetControlRotation();
			const float Move = LGCore::PitchRecenter(FRotator::NormalizeAxis(R.Pitch), GetWorld()->GetTimeSeconds() - Arin->GetLastManualLook(), Dt);
			if (Move != 0.f) { R.Pitch += Move; C->SetControlRotation(R); }
		}

	if (SpinMix > 0.05f && !(Giant && GiantMix > 0.05f) && !bFreeLook)
		if (AController* C = Arin->GetController())
		{
			FRotator R = C->GetControlRotation();
			R.Pitch += FMath::FindDeltaAngleDegrees(R.Pitch, -LGUE3::SpinLensPitch) * Damp(0.06f, Dt) * SpinMix;
			C->SetControlRotation(R);
		}
	// in play the view's pitch
	// stays in the play band (LGCore::ClampViewPitch; 1.0.49: EYE's own band while it is on); a cutscene's own cameras are
	// not this rig's
	if (!Arin->IsCinematic())
		if (AController* C = Arin->GetController())
		{
			FRotator R = C->GetControlRotation();
			const float Pit = FRotator::NormalizeAxis(R.Pitch), PitchWant = ClampPlayPitch(Pit, bFreeLook);
			if (!FMath::IsNearlyEqual(Pit, PitchWant, 0.01f)) { R.Pitch = PitchWant; C->SetControlRotation(R); }
		}
	// the pranam shot turns the view itself, the short way round, from where the player left it (set whole each
	// frame, so nothing else turns it meanwhile)
	if (bPranam)
		if (AController* C = Arin->GetController())
			C->SetControlRotation(FRotator(FMath::Lerp(PranamFromPitch, PranamPitch, PranamMix), PranamFromYaw + FMath::FindDeltaAngleDegrees(PranamFromYaw, PranamToYaw) * PranamMix, 0.f));
	// (EYE did not look up): a view tilted up brings the lens down low behind him and in
	// closer (LGCore::FreeLook::LookUp), so the arm never reaches under the ground and the sky fills the frame over his head;
	// level or lower, and in the shots that frame him their own way (a scene, the pranam, the cyclone, the finisher, death),
	// the arm stays as above
	{
		const bool bOwnShot = Arin->IsCinematic() || HasOwnShot() || PitMix > 0.05f;
		// (a boss fight keeps its own flat band, LGCore::ClampBossViewPitch, unless EYE is on)
		const bool bBossBand = (BossMix > 0.05f || GiantMix > 0.05f) && !bFreeLook;
		const AController* C = Arin->GetController();
		const float Pit = C ? static_cast<float>(FRotator::NormalizeAxis(C->GetControlRotation().Pitch)) : 0.f;
		const LGCore::FreeLook::FArm Up = LookUpOn() && !bOwnShot && !bBossBand ? LGCore::FreeLook::LookUp(Pit, Arm->TargetArmLength, PivotHeight) : LGCore::FreeLook::FArm{ Arm->TargetArmLength, PivotHeight, 0.f, 0.f };
		LookUpShare = Up.Share;
		if (Up.Share > 0.f)
		{
			Arm->TargetArmLength = Up.Length;
			Arm->SetRelativeLocation(Arm->GetRelativeLocation() - FVector(0.f, 0.f, PivotHeight - Up.PivotZ));
			Arm->SocketOffset.Z += Up.LensUp;
		}
		EyeMix += ((LookUpOn() && Arin->IsFreeLookHeld() && !bOwnShot ? 1.f : 0.f) - EyeMix) * Damp(LGCore::FreeLook::EyeFovEase * 0.5f, Dt);
	}
	// impact spring: stiff and slightly under-damped, so a jolt lands sharp and settles in ~0.15 s
	const float Stiff = 900.f, Damping = 2.f * FMath::Sqrt(Stiff) * 0.55f, H = Dt / 4.f;
	for (int32 N = 0; N < 4; ++N)
	{
		KickVel += (-Stiff * KickPos - Damping * KickVel) * H;
		KickPos += KickVel * H;
	}
	// handheld drift: a sum of incommensurate sines, a little more while running
	const float Speed = Arin->GetVelocity().Size2D() / 100.f;
	// (the handheld drift too: at the default 35% it is a third of what it was)
	const float Hand = (1.f + FMath::Clamp(Speed / 6.f, 0.f, 1.f) * 0.8f) * FMath::Max(0.15f, ShakeMul);
	auto Drift = [this](float A, float B, float C) { const float T = static_cast<float>(Time); return FMath::Sin(T * A) * 0.55f + FMath::Sin(T * B + 1.7f) * 0.3f + FMath::Sin(T * C + 4.1f) * 0.15f; };
	// trauma shake: offset grows with its square so taps stay subtle
	Trauma = FMath::Max(0.f, Trauma - Dt * 1.6f);
	const float K2 = Trauma * Trauma, T = static_cast<float>(Time);
	auto Noise = [T](float F, float P) { return FMath::Sin(T * F + P) * 0.6f + FMath::Sin(T * F * 2.31f + P * 1.7f) * 0.4f; };
	const FVector Offset(0.f,
		(KickPos.X + Drift(0.71f, 1.37f, 2.9f) * 0.012f * Hand + Noise(41.f, 0.3f) * 0.06f * K2) * 100.f,
		(KickPos.Y + Drift(0.53f, 1.13f, 2.3f) * 0.01f * Hand + Noise(47.f, 1.9f) * 0.05f * K2) * 100.f);
	Camera->SetRelativeLocation(Offset);
	const float Pitch = FMath::RadiansToDegrees(KickPos.Z * 0.5f + Drift(0.61f, 0.97f, 1.9f) * 0.006f * Hand) + Lift * 0.02f;
	const float Roll = FMath::RadiansToDegrees(Drift(0.37f, 0.79f, 1.7f) * 0.0035f * Hand + KickPos.X * RollKick + Noise(29.f, 4.1f) * 0.02f * K2);
	Camera->SetRelativeRotation(FRotator(Pitch, FMath::RadiansToDegrees(Drift(0.43f, 0.89f, 2.1f) * 0.004f * Hand), Roll));

	FovPunch *= FMath::Exp(-Dt * 6.f);
	const float FovWant = (bSprint && Speed > 5.f ? FovSprint : bCombat ? FovCombat : Fov) - (Pulled > 0.2f ? 1.5f : 0.f) + FovPunch - 7.f * CloseMix + 8.f * WideMix + LGCore::FreeLook::EyeFovAdd * EyeMix;
	CurrentFov += (FovWant - CurrentFov) * Damp(0.25f, Dt);
	// vertical FOV to UE's horizontal one for this viewport
	float Aspect = 16.f / 9.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f && Size.Y > 1.f) Aspect = Size.X / Size.Y;
	}
	Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(CurrentFov) * 0.5f) * Aspect)));
#if !UE_BUILD_SHIPPING
	CaptureFrame(Arin, Target, Dt);
#endif
}

// store capture (-devCaptureCam=<deg>): the lens leaves Arin's back and stands <deg> off the line between him and his
// foe, far enough back that both bodies fit in a 9:16 slice of the frame's middle, looking a little down at their middle.
// Picture only: the control rotation (the stick's basis and the bot's steering) is untouched. Cutscenes keep their cameras.
void ULGCameraRig::CaptureFrame(ALGCharacter* Arin, AActor* Target, float Dt)
{
	static const float Deg = [] { float D = 0.f; FParse::Value(LGLaunch::Line(), TEXT("devCaptureCam="), D); return D; }();
	if (Deg <= 0.f || !Camera) return;
	const ALGEnemy* Foe = Cast<ALGEnemy>(Target);
	if (!Foe || Foe->IsDead() || Foe->IsHidden()) Foe = Arin->NearestFoe(2500.f);
	const bool bOn = Foe && !Foe->IsDead() && !Arin->IsCinematic();
	const FVector RigPos = Camera->GetComponentLocation();
	const FRotator RigRot = Camera->GetComponentRotation();
	if (bOn)
	{
		const FVector A = Arin->GetActorLocation(), F = Foe->GetActorLocation();
		FVector Axis = (F - A) * FVector(1, 1, 0);
		const float Sep = Axis.Size();
		Axis = Sep > 1.f ? Axis / Sep : Arin->GetActorForwardVector();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Axis);
		if (CapSide == 0) CapSide = FVector::DotProduct(RigPos - A, Side) >= 0.f ? 1 : -1;
		const float H = FMath::Max(190.f, Foe->BodyHeight());
		const float FeetZ = FMath::Min(A.Z - CapsuleHalfHeight, F.Z - Foe->GetSimpleCollisionHalfHeight());
		const float Rad = FMath::DegreesToRadians(Deg);
		const FVector Back = -Axis * FMath::Cos(Rad) + Side * (CapSide * FMath::Sin(Rad));
		// (the frame's height V: the taller body at 70% of it, and both bodies across 90% of a 9:16 slice, 0.56 V wide)
		const float Across = Sep * FMath::Sin(Rad) + 140.f;
		const float V = FMath::Max(H / 0.7f, Across / 0.5f);
		const float R = FMath::Clamp(V * 0.5f / FMath::Tan(FMath::DegreesToRadians(CurrentFov) * 0.5f), 420.f, 2600.f);
		const FVector Look = FVector((A.X + F.X) * 0.5f, (A.Y + F.Y) * 0.5f, FeetZ + FMath::Max(95.f, H * 0.42f));
		FVector Want = Look + Back * R + FVector(0.f, 0.f, R * 0.2f);
		// (a wall or rock between: the lens comes in to its near side)
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGCaptureCam), false, Arin);
		Q.AddIgnoredActor(Foe);
		if (GetWorld()->SweepSingleByChannel(Hit, Look, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Q)) Want = Hit.Location;
		if (CapMix <= 0.001f) { CapPos = Want; CapLook = Look; }
		CapPos += (Want - CapPos) * Damp(0.35f, Dt);
		CapLook += (Look - CapLook) * Damp(0.2f, Dt);
	}
	else CapSide = 0;
	CapMix += ((bOn ? 1.f : 0.f) - CapMix) * Damp(bOn ? 0.15f : 0.25f, Dt);
	if (CapMix <= 0.001f) return;
	const FRotator CapRot = (CapLook - CapPos).Rotation();
	Camera->SetWorldLocationAndRotation(FMath::Lerp(RigPos, CapPos, CapMix), FQuat::Slerp(RigRot.Quaternion(), CapRot.Quaternion(), CapMix));
}

// release F01+F1: v0.6's hero bodies fill the frame when the lens ends up inside one or one stands between the lens and
// Arin (foes ignore the camera channel: blocking pulled the arm to Arin's feet in v0.5). Small foes are hidden while
// they occlude; a live giant shortens the arm so the lens stays outside it; in a cutscene a giant the lens is inside
// steps back out of the shot's lens; a dead giant sinks into the ground after its fall (F2: a corpse hung in mid-air).
void ULGCameraRig::UpdateOcclusion(ALGCharacter* Arin, float Dt)
{
	GiantArmLimit = 0.f;
	APlayerController* PC = Cast<APlayerController>(Arin->GetController());
	if (!PC || !PC->PlayerCameraManager) return;
	// the lens never swings near top-down (or under the ground looking up)
	// (EYE's own band while it is on, so the drag's input reaches it; the play band is the rig's clamp below)
	const bool bEye = LookUpOn() && Arin->IsFreeLooking();
	PC->PlayerCameraManager->ViewPitchMin = bEye ? LGCore::FreeLook::EyePitchMin : -45.f;
	PC->PlayerCameraManager->ViewPitchMax = bEye ? LGCore::FreeLook::EyePitchMax : FMath::Max(40.f, LGCore::PitchMax);
	const FVector Lens = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Pivot = Arin->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const bool bCine = Arin->IsCinematic();
	// in play no living foe is
	// put away, a dead one only while the lens is inside his body as it lies; the lens keeps off them (ULGCameraGuard::SolidLens)
	const bool bStay = LGUE3::FoesOn() && !bCine;
	TSet<TWeakObjectPtr<ALGEnemy>> Now;
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
	{
		ALGEnemy* E = *It;
		if (!E || E->IsHidden()) continue;
		const FVector At = E->GetActorLocation();
		if (FVector::Dist2D(At, Lens) > 2500.f) continue;
		const float FeetZ = E->GetFeetZ();
		const float Top = FeetZ + E->GetBodyHeight() * 100.f;
		const float R = E->GetBodyRadius() * 100.f + (E->IsBoss() ? 60.f : 45.f);
		const bool bGiant = E->IsBoss() && E->IsGiant();
		if (bGiant)
		{
			// (a dead giant settles, lies and sinks on its own: ALGEnemy::TickCorpse)
			if (E->IsDead()) continue;
			const float D = FVector::Dist2D(Lens, At);
			const bool bInside = D < R + 40.f && Lens.Z > FeetZ - 50.f && Lens.Z < Top + 60.f;
			if (bCine)
			{
				// a shot framed for the old body: the giant steps back from the lens until it is outside (swept)
				if (bInside)
				{
					FVector Away = (At - Lens) * FVector(1, 1, 0);
					if (Away.IsNearlyZero()) Away = PC->PlayerCameraManager->GetCameraRotation().Vector() * FVector(1, 1, 0);
					E->AddActorWorldOffset(Away.GetSafeNormal() * FMath::Min(R + 80.f - D, 400.f * Dt + 40.f), true);
				}
				continue;
			}
			// in play: the arm stops short of the giant's body (ray from the pivot toward the lens, 2D circle entry)
			const FVector2D P(Pivot), L(Lens), C(At);
			const FVector2D Dir = (L - P).GetSafeNormal();
			const float Len = FVector2D::Distance(P, L);
			const FVector2D F = P - C;
			const float B = FVector2D::DotProduct(F, Dir), Cc = F.SizeSquared() - FMath::Square(R + 40.f);
			const float Disc = B * B - Cc;
			if (Disc > 0.f && Cc > 0.f)
			{
				const float Enter = -B - FMath::Sqrt(Disc);
				if (Enter > 0.f && Enter < Len) GiantArmLimit = FMath::Max(140.f, Enter - 30.f);
			}
			continue;
		}
		if (E->IsBoss() && !E->IsDead() && !bCine) continue; // a man-sized boss stays in sight in its fight
		if (bStay)
		{
			// (his bones are asked only once the lens is within his mesh's own box: a body on the ground never has it there)
			if (E->IsDead() && E->GetMesh() && E->GetMesh()->Bounds.GetBox().ExpandBy(10.f).IsInsideOrOn(Lens) && LGCore::CamSteady::FoeAway(true, LGUE3::BodyCm(E, Lens))) Now.Add(E);
			continue;
		}
		// (a) the lens inside or right against the body
		bool bOcclude = FVector::Dist2D(Lens, At) < R + 70.f && Lens.Z > FeetZ - 50.f && Lens.Z < Top + 80.f;
		// (b) the body across the line from the lens to Arin's chest (not at Arin's end of it)
		if (!bOcclude)
		{
			const FVector2D L(Lens), P(Pivot), C(At);
			const FVector2D Seg = P - L;
			const float SegLen2 = Seg.SizeSquared();
			if (SegLen2 > 1.f)
			{
				const float T = FMath::Clamp(FVector2D::DotProduct(C - L, Seg) / SegLen2, 0.f, 1.f);
				const float Z = FMath::Lerp(Lens.Z, Pivot.Z, T);
				bOcclude = T > 0.02f && T < 0.85f && FVector2D::Distance(L + Seg * T, C) < R && Z > FeetZ - 20.f && Z < Top + 20.f;
			}
		}
		if (bOcclude) Now.Add(E);
	}
	// hide the newly occluding, show those clear for 0.25 s (component hidden-in-game: the kinds' own actor hiding and
	// per-part visibility are left alone)
	// round 3: un-hiding every part showed the hidden motion-driver mannequin standing beside a lying corpse ("dead
	// foes stay standing"): hide only parts that were visible, and show again only those
	auto SetFaded = [this](ALGEnemy* E, bool bHide)
	{
		if (bHide)
		{
			TArray<TWeakObjectPtr<USceneComponent>>& Hid = FadedParts.FindOrAdd(E);
			TInlineComponentArray<USceneComponent*> Parts(E);
			for (USceneComponent* Part : Parts)
				if (Part && !Part->bHiddenInGame) { Part->SetHiddenInGame(true); Hid.Add(Part); }
			return;
		}
		TArray<TWeakObjectPtr<USceneComponent>> Hid;
		if (FadedParts.RemoveAndCopyValue(E, Hid))
			for (const TWeakObjectPtr<USceneComponent>& Part : Hid) if (Part.IsValid()) Part->SetHiddenInGame(false);
	};
	for (const TWeakObjectPtr<ALGEnemy>& E : Now)
	{
		if (float* Clear = Faded.Find(E)) { *Clear = 0.f; continue; }
#if !UE_BUILD_SHIPPING
		UE_LOG(LogLastGod, Log, TEXT("CamRig hide foe %s %s, lens %.0f cm from him, %.0f cm from Arin"), *GetNameSafe(E.Get()), E->IsDead() ? TEXT("dead") : TEXT("alive"),
			FVector::Dist2D(Lens, E->GetActorLocation()), FVector::Dist2D(Lens, Pivot));
#endif
		Faded.Add(E, 0.f);
		SetFaded(E.Get(), true);
	}
	for (auto It = Faded.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) { FadedParts.Remove(It.Key()); It.RemoveCurrent(); continue; }
		if (Now.Contains(It.Key())) continue;
		It.Value() += Dt;
		if (It.Value() >= 0.25f)
		{
			SetFaded(It.Key().Get(), false);
			It.RemoveCurrent();
		}
	}
}

void ULGCameraRig::SetDeath(float PullBack, float Desaturation, float Vignette)
{
	DeathPull = FMath::Clamp(PullBack, 0.f, 1.f);
	if (!Camera) return;
	FPostProcessSettings& PP = Camera->PostProcessSettings;
	const bool bWant = Desaturation > 0.001f || Vignette > 0.001f;
	if (bWant && !bDeathGrade)
	{
		// (what the camera had before: the looks set these on post-process volumes, so the camera's own are usually off)
		bDeathGrade = true;
		bWasSatOverride = PP.bOverride_ColorSaturation;
		WasSaturation = PP.ColorSaturation;
		bWasVigOverride = PP.bOverride_VignetteIntensity;
		WasVignette = PP.bOverride_VignetteIntensity ? PP.VignetteIntensity : 0.4f;
	}
	if (!bDeathGrade) return;
	if (!bWant)
	{
		bDeathGrade = false;
		PP.bOverride_ColorSaturation = bWasSatOverride;
		PP.ColorSaturation = WasSaturation;
		PP.bOverride_VignetteIntensity = bWasVigOverride;
		PP.VignetteIntensity = WasVignette;
		return;
	}
	const float D = 1.f - FMath::Clamp(Desaturation, 0.f, 1.f);
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(WasSaturation.X * D, WasSaturation.Y * D, WasSaturation.Z * D, WasSaturation.W);
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = FMath::Lerp(WasVignette, 1.f, FMath::Clamp(Vignette, 0.f, 1.f));
}
