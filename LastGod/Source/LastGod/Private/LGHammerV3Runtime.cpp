// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// hammer finisher v3 (lg.HammerFinisherV3, default 1; 0 = v2 in LGHammerRuntime.cpp). v2 was prompts, slow motion and hit-stop over the fight's own lens and the fight's own clips. v3 plays a PAIRED
// clip on each body in every beat (Content/Characters/Finisher, keyed in Blender on their own skeletons:
// Scripts/blender_hammer_finisher_v3.py):
//   CATCH   his overhead slam comes down; Arin catches the haft over his head with both hands, knees giving
//   RESIST  (tap fast) both strain and shake, the hammer head trembling between them; Arin rises a level as the taps land
//   TWIST   (swipe) Arin wrenches the haft sideways; Veyr's left hand is torn off it
//   RIP     (hold) a tug-of-war loop, then the yank: the hammer changes hands at the swap frame; Veyr stumbles back empty-handed
//   STRIKE  (tap) Arin spins with it and smashes him; Veyr is thrown and falls
// While a prompt waits both bodies play a strain loop, never a held pose. Slow motion only as 0.3 s accents at 0.6;
// hit-stop only on the catch, the swap and the kill. The two are kept on one line: Arin is warped onto Veyr's catch
// point as the slam falls, and the clips' travel (the stumble, the throw, Arin's step into the blow) moves the actors
// themselves, so each capsule ends under its body. The lens is the scene's own camera, never the fight's: a close low
// two-shot on the catch, a push-in on the struggle, an orbit through the twist and the tug, the rip in profile, and a
// wide low shot on the kill, each impact shaking it along the blow. The play HUD and the buttons step back; only the
// prompt's word stands, at the hands. A miss still shoves Arin off and the finisher re-arms from the catch (never a
// fight restart); a bot's run passes the prompts by itself (lg.QAFinisherAuto); the title card and the lesson follow.
#include "LGEnemy.h"
#include "LGSolid.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAnimInstance.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"
#include "LGLaterOpen.h"
#include "LGFX.h"
#include "LGGameplay.h"
#include "LGTetherComponent.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGMusic.h"
#include "LGTypes.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	namespace H = LGCore::Hammer;
	TAutoConsoleVariable<float> CVarV3Pair(TEXT("lg.HammerV3Pair"), 0.f, TEXT("v3 finisher: Arin's distance from Veyr on the catch, cm (0 = the clips' own, H::V3PairCm scaled by Veyr's size)"));
	TAutoConsoleVariable<float> CVarV3Fill(TEXT("lg.HammerV3Fill"), 520.f, TEXT("v3 finisher: a soft light beside the scene's lens, candelas (the arena's dark corners left the pair in silhouette; 0 = none)"));
	TAutoConsoleVariable<int32> CVarV3Cam(TEXT("lg.HammerV3Cam"), 1, TEXT("v3 finisher: the scene's own lens (0 = the fight's lens, as v2)"));
	TAutoConsoleVariable<int32> CVarV3Side(TEXT("lg.HammerV3Side"), 0, TEXT("v3 finisher: the lens's side of the pair (0 = Arin's right, the hammer's side, unless a wall is close there or the ground rises and his left is clearer, 1 = always his left, 2 = always his right)"));
	// (stays off. The clips hold the left hand on the haft themselves: it is keyed there, 27 cm from the right fist as he is drawn, and
	// measured in the game with this off (48 lines of lg.HammerV3Log, four runs) its wrist is a palm, 8 to 11 cm, off the haft's line and
	// 22 to 28 cm from the right one in 33 of them, the other 15 where a swing ends and it slides up the haft. That line goes through the
	// right fist and does not move with the hammer's size. On, it would undo those slides, and take both hands on Veyr's haft too)
	TAutoConsoleVariable<int32> CVarV3Hands(TEXT("lg.HammerV3Hands"), 0, TEXT("v3 finisher: Arin's wrists held on the haft by IK on top of the clips (0 = the clips alone)"));

	TAutoConsoleVariable<float> CVarQAV3BackRoom(TEXT("lg.QAV3BackRoom"), -1.f, TEXT("QA (default -1: off): the v3 finisher finds at most this many cm of room behind Veyr, as when it begins with his back to a wall"));
	TAutoConsoleVariable<int32> CVarV3Log(TEXT("lg.HammerV3Log"), 0, TEXT("QA: the v3 finisher logs, three times a second, how far Arin's wrists are from the haft and the ground under each of them"));

	float Smooth(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

	// the scene's clips alone on a body: no foot IK under them (they are keyed on one flat floor)
	void SceneClips(const ACharacter* Who, bool bOn)
	{
		if (ULGAnimInstance* Anim = Who && Who->GetMesh() ? Cast<ULGAnimInstance>(Who->GetMesh()->GetAnimInstance()) : nullptr) Anim->bSceneClips = bOn;
	}

	// Veyr's size against the body the clips were keyed on (his mesh's world scale over H::V3VeyrScale)
	FVector HaftPoint(const USkeletalMeshComponent* Body, float Along)
	{
		if (!Body || Body->GetBoneIndex(TEXT("weapon_r")) == INDEX_NONE) return FVector::ZeroVector;
		const FTransform G = Body->GetSocketTransform(TEXT("weapon_r"));
		return G.TransformPosition(FVector(0.f, Along, 0.f));
	}
}

void ALGEnemy::FinisherBeatV3(LGCore::Hammer::EEvent E)
{
	ALGCharacter* A = Arin();
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	const FVector Haft = HaftPoint(GetMesh(), H::V3HeadAt * 0.6f);
	switch (E)
	{
	case H::EEvent::Started:
	{
		if (InBossMove()) EndBossMove();
		KindAttack = NAME_None;
		ComboLeft = 0;
		ShowVeyrMarks(false, 0.f);
		SetState(ELGFoeState::Stagger, 60.f);
		// (no procedural reel on him: the clips own the body)
		LeanTime = 9.f; LeanDeg = TwistDeg = 0.f;
		SetTell(0.f, FLinearColor::Black);
		bV3Scene = true;
		SceneClips(this, true);
		SceneClips(A, true);
		V3ArinKey = V3VeyrKey = NAME_None;
		V3ShotT = 0.f;
		V3KillFx = -1.f;
		if (A)
		{
			A->SetFinisherFoe(this);
			A->WarmFinisherHammer(); // (made by now in any case: the swap is seconds away)
			A->SceneHands(true);
			A->BotLockOn(this);
			A->GetCharacterMovement()->StopMovementImmediately();
			// the line the two of them stand on: Veyr where he is, facing Arin; Arin warped onto the catch point
			V3Axis = (A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			if (V3Axis.IsNearlyZero()) V3Axis = GetActorForwardVector();
			V3VeyrAt = GetActorLocation();
			// the room behind him for the rip and the throw (up to 380 cm), his own capsule swept on his own channel
			V3BackRoom = 1.0e6f;
			if (const UCapsuleComponent* Cap = GetCapsuleComponent())
			{
				FCollisionQueryParams BQ(SCENE_QUERY_STAT(LGV3BackRoom), false, this);
				BQ.AddIgnoredActor(A);
				FHitResult Hit;
				const FVector From = V3VeyrAt + FVector(0.f, 0.f, 10.f);
				if (GetWorld()->SweepSingleByChannel(Hit, From, From - V3Axis * 400.f, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight() - 10.f), BQ) && !Hit.bStartPenetrating)
					V3BackRoom = FMath::Max(0.f, Hit.Distance - 10.f);
#if !UE_BUILD_SHIPPING
				// (QA: lg.QAV3BackRoom 30 stands a wall that near behind him, the finisher begun in a corner)
				if (const float Wall = CVarQAV3BackRoom.GetValueOnGameThread(); Wall >= 0.f) V3BackRoom = FMath::Min(V3BackRoom, Wall);
#endif
				UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: %.0f cm of room behind him for the rip and the throw"), FMath::Min(V3BackRoom, 400.f));
			}
			const float Pair = CVarV3Pair.GetValueOnGameThread() > 1.f ? CVarV3Pair.GetValueOnGameThread() : H::V3PairCm;
			V3ArinAt = V3VeyrAt + V3Axis * Pair;
			V3ArinAt.Z = A->GetActorLocation().Z;
			V3Warp = 0.f;
			SetActorRotation(FRotator(0.f, V3Axis.Rotation().Yaw + H::V3VeyrYaw, 0.f));
			// the lens's side: Arin's right, where the hammer is once it is his (from his left the rip's end and the ready
			// stance hid it behind his own body: run f10), his left when a wall is close or the ground rises on the right
			{
				const FVector Mid((V3VeyrAt.X + V3ArinAt.X) * 0.5f, (V3VeyrAt.Y + V3ArinAt.Y) * 0.5f, A->GetActorLocation().Z + 60.f);
				const FVector Left = FVector::CrossProduct(FVector::UpVector, V3Axis); // (the pair frame's -Y: X runs from Arin to Veyr)
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGV3Side), false, this);
				Q.AddIgnoredActor(A);
				auto Room = [&](float Sign)
				{
					FHitResult Hit;
					return GetWorld()->SweepSingleByObjectType(Hit, Mid, Mid + Left * Sign * 1000.f, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(22.f), Q) ? Hit.Distance : 1000.f;
				};
				// (and the ground there: on a rise the lens is lifted over the pair and every low shot turns into a high one)
				const float Floor = static_cast<float>(A->GetActorLocation().Z) - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				auto Rise = [&](float Sign)
				{
					float Worst = 0.f;
					for (const float Out : { 350.f, 550.f, 750.f })
					{
						const FVector P = Mid + Left * Sign * Out;
						FHitResult Hit;
						if (GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 350.f), P - FVector(0, 0, 500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
							Worst = FMath::Max(Worst, static_cast<float>(Hit.ImpactPoint.Z) - Floor);
					}
					return Worst;
				};
				const float L = Room(1.f), R = Room(-1.f), LUp = Rise(1.f), RUp = Rise(-1.f);
				const float LCost = FMath::Max(0.f, 800.f - L) / 8.f + FMath::Max(0.f, LUp - 40.f), RCost = FMath::Max(0.f, 800.f - R) / 8.f + FMath::Max(0.f, RUp - 40.f);
				const int32 Want = CVarV3Side.GetValueOnGameThread();
				V3Side = Want == 1 ? 1.f : Want == 2 ? -1.f : RCost > LCost + 25.f ? 1.f : -1.f;
				V3KillTruck = 0.f;
				UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: lens on his %s (room %.0f cm left, %.0f right; the ground rises %.0f cm left, %.0f right)"), V3Side > 0.f ? TEXT("left") : TEXT("right"), L, R, LUp, RUp);
			}
		}
		LGAudio::Event(this, TEXT("hammer.whoosh"), GetActorLocation() + FVector(0, 0, 250.f), 1.f, TEXT("finisher slam"));
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: started (%s, try %d, %d missed)"), HammerFinisher.bAuto ? TEXT("auto") : TEXT("player"), HammerFinisher.Starts, HammerFinisher.Fails);
		break;
	}
	case H::EEvent::Caught:
		LGAudio::Event(this, TEXT("hammer.clang"), Haft, 1.f, TEXT("hammer caught"));
		if (FX) FX->Spawn(TEXT("veyrHit"), Haft, GetActorRotation(), 0.8f, 1.f);
		V3ShakeT = 0.f; V3ShakeAmp = 14.f; V3ShakeDir = FVector(0, 0, -1);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: his slam caught"));
		break;
	case H::EEvent::PromptShown:
		if (HammerFinisher.PoundWaits()) { UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: prompt %s / TAP (blow %d of %d, %.2f s)"), UTF8_TO_TCHAR(H::PoundWord), HammerFinisher.BlowIx + 1, HammerFinisher.BlowsInAll(), H::PoundWindow); }
		else { UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: prompt %s / %s (%.1f s)"), UTF8_TO_TCHAR(H::PromptWord(HammerFinisher.Current())), UTF8_TO_TCHAR(H::PromptInput(HammerFinisher.Current())), HammerFinisher.Window()); }
		LGAudio::Event(this, TEXT("finisher.prompt"), Haft, 0.8f);
		break;
	case H::EEvent::BlowSwung:
		// the beatdown: one of the hammer's own blows goes up (asked for by a tap, or by itself, weaker). a
		// blow asked for in the air cuts the last one's recovery: its clip takes over mid-swing (the Cue below, a new key)
		if (A) LGAudio::Event(this, TEXT("hammer.whoosh"), A->GetActorLocation() + FVector(0, 0, 120.f), HammerFinisher.bWeak ? 0.7f : 1.f, TEXT("beatdown swing"));
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: beatdown blow %d of %d swings%s"), HammerFinisher.BlowIx + 1, HammerFinisher.BlowsInAll(), HammerFinisher.bWeak ? TEXT(" (unasked: weaker)") : TEXT(""));
		break;
	case H::EEvent::BlowLanded:
	{
		// it lands on him: sparks and blood where the head meets him, the ground's answer under his feet, the hammer's
		// impact, the lens thrown along the blow (each blow harder than the last), and a share of what health he has
		// left, never his last (he dies by the killing blow)
		const int32 N = HammerFinisher.Landed;
		// (the ramp spread over however many blows there are: five on 0.8 + 0.1 a blow ran to 1.3, near the kill's)
		const float Hard = H::PoundHard(N, HammerFinisher.PoundBlows, HammerFinisher.bWeak);
		FVector Blow = GetActorLocation() + FVector(0, 0, 130.f), Head = Blow;
		if (A && A->GetHammerMesh()) Head = Blow = A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r")).TransformPosition(FVector(0.f, -150.f, 0.f));
		// (where it meets him. A blow aimed at his head: on his helm as it is drawn. A body blow: at the hammer's
		// head, which at the blow's own time is on him)
		if (A)
		{
			const FVector Helm = V3HeadPoint();
			UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: blow %d: hammer head %.0f cm from Arin along the line, %.0f over his middle; his helm %.0f, %.0f (down %.2f)%s"), N,
				FVector::DotProduct(A->GetActorLocation() - Head, V3Axis), Head.Z - A->GetActorLocation().Z,
				FVector::DotProduct(A->GetActorLocation() - Helm, V3Axis), Helm.Z - A->GetActorLocation().Z, H::V3BowWeight(HammerFinisher), H::PoundAimsHead(N) ? TEXT(": the head blow") : TEXT(""));
			if (H::PoundAimsHead(N)) Blow = Helm;
		}
		if (bV3CamOn) Blow += (V3CamPos - Blow).GetSafeNormal() * 18.f;
		if (FX)
		{
			FX->Spawn(TEXT("veyrHit"), Blow, GetActorRotation(), 1.f, 1.6f * Hard);
			FX->Spawn(TEXT("hit"), Blow, (-V3Axis).Rotation(), 1.f, 2.f * Hard);
			FX->SpawnHit(StaticEnum<ELGFoeKind>()->GetNameStringByValue(static_cast<int64>(Kind)), this, Blow, -V3Axis, 1.f, GetActorScale3D().Z);
			if (N == HammerFinisher.PoundBlows)
				FX->Spawn(TEXT("crack"), GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), GetActorRotation(), 1.f, 1.2f);
		}
		LGAudio::Event(this, TEXT("hammer.impact"), Blow, FMath::Min(1.f, 0.75f + 0.1f * static_cast<float>(N)) * (HammerFinisher.bWeak ? 0.75f : 1.f), TEXT("beatdown blow"));
		V3ShakeT = 0.f; V3ShakeAmp = 13.f * Hard + 3.f; V3ShakeDir = (V3Axis * 0.8f + FVector(0, 0, -0.5f)).GetSafeNormal();
		// (his reel starts again from its first frame under the blow: the body answers it)
		V3VeyrKey = NAME_None;
		const float Before = Health->GetHealth();
		const float Takes = H::PoundDamage(Before, Health->GetMaxHealth(), HammerFinisher.PoundBlows, HammerFinisher.bWeak);
		if (Takes > 0.f) Health->ApplyDamage(Takes);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: beatdown blow %d of %d lands%s; his health %.0f -> %.0f of %.0f (dead %d)"), N, HammerFinisher.BlowsInAll(), HammerFinisher.bWeak ? TEXT(" (weaker)") : TEXT(""),
			Before, Health->GetHealth(), Health->GetMaxHealth(), IsDead() ? 1 : 0);
		break;
	}
	case H::EEvent::Mashed:
		V3ShakeT = 0.f; V3ShakeAmp = FMath::Max(V3ShakeAmp * 0.5f, 3.f); V3ShakeDir = FVector(0, 0, 1);
		if ((HammerFinisher.Mashes % 2) == 1) LGAudio::Event(this, TEXT("hit.shield"), Haft, 0.35f, TEXT("hammer strain"));
		break;
	case H::EEvent::StepPassed:
	{
		const int32 Done = HammerFinisher.Step;
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: step %d passed%s"), Done, HammerFinisher.bRipStrike ? TEXT(" (the strike alone: the rip, then the blow)") : TEXT(""));
		if (HammerFinisher.Phase == H::EPhase::Beat && Done == 2)
		{
			// TWIST: the wrench; his left hand torn off the haft (the clips), a scrape of iron
			LGAudio::Event(this, TEXT("hammer.clang"), Haft, 0.8f, TEXT("hammer twist"));
			V3ShakeT = 0.f; V3ShakeAmp = 8.f; V3ShakeDir = V3Axis.RotateAngleAxis(90.f, FVector::UpVector);
		}
		else if (HammerFinisher.Phase == H::EPhase::Beat)
			LGAudio::Event(this, TEXT("hammer.clang"), Haft, 0.9f, TEXT("hammer resist"));
		else if (HammerFinisher.Phase == H::EPhase::Spin)
			LGAudio::Event(this, TEXT("hammer.whoosh"), Haft, 1.f, TEXT("hammer rip"));
		break;
	}
	case H::EEvent::Spun:
	{
		// the swap frame: Veyr's hammer gone from his hands, the same hammer in Arin's, where it was
		FTransform Was = FTransform::Identity;
		bool bWas = false;
		if (GetMesh() && GetMesh()->GetBoneIndex(TEXT("weapon_r")) != INDEX_NONE) { Was = GetMesh()->GetSocketTransform(TEXT("weapon_r")); bWas = true; }
		if (A) A->ShowFinisherHammer(true, bWas ? &Was : nullptr);
		// (the same hammer: it keeps the look it had in his hands. Arin's copy drew the mesh's plain material, and the
		// blue head went black on the frame it changed hands)
		if (A && A->GetHammerMesh() && GetMesh())
		{
			const TArray<FName> Names = GetMesh()->GetMaterialSlotNames();
			for (int32 I = 0; I < Names.Num(); ++I)
				if (Names[I] == FName(TEXT("M04_Hammer_skin04")))
				{
					// (his own copy of that look, not Veyr's instance: ULGBossLook writes Burn, Flash and Frost into Veyr's
					// every frame, so the hammer in Arin's hands flashed with each blow on Veyr and kept the last burn after
					// he died. Tablet, r58: an orange patch on Arin's back from the strike on, into the next chapter)
					UMaterialInterface* His = GetMesh()->GetMaterial(I);
					UMaterialInstanceDynamic* Src = Cast<UMaterialInstanceDynamic>(His);
					UMaterialInstanceDynamic* Own = His ? UMaterialInstanceDynamic::Create(Src && Src->Parent ? Src->Parent.Get() : His, A->GetHammerMesh()) : nullptr;
					if (Own && Src) Own->CopyParameterOverrides(Src);
					if (Own) for (const TCHAR* P : { TEXT("Burn"), TEXT("Flash"), TEXT("Frost") }) Own->SetScalarParameterValue(P, 0.f);
					A->GetHammerMesh()->SetMaterial(I, Own ? Own : His);
				}
		}
		// (Arin's is shown first; Veyr's is hidden once Arin's is really being drawn, the frame after at the soonest:
		// TickFinisherV3. Hidden here, on the same frame, there was no hammer on screen whenever Arin's was late)
		bV3HammerLate = true;
		LGAudio::Event(this, TEXT("hammer.impact"), Haft, 1.f, TEXT("hammer torn away"));
		if (FX) FX->Spawn(TEXT("veyrHit"), Haft, GetActorRotation(), 0.6f, 0.9f);
		V3ShakeT = 0.f; V3ShakeAmp = 12.f; V3ShakeDir = V3Axis;
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: the hammer changes hands"));
		break;
	}
	case H::EEvent::Won:
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: won (%d tries, %d missed)"), HammerFinisher.Starts, HammerFinisher.Fails);
		if (A) LGAudio::Event(this, TEXT("hammer.whoosh"), A->GetActorLocation() + FVector(0, 0, 120.f), 1.f, TEXT("hammer spin"));
		if (A) A->GetMesh()->AddTickPrerequisiteActor(this); // (his body is posed after the scene's clock has moved, not a picture behind Veyr's)
		ULGMusicSubsystem::HammerSting(this);
		break;
	case H::EEvent::Failed:
	{
		// a miss: he throws Arin off (6% of his health); if the hammer had already changed hands it goes back to his;
		// the scene lets go (the fight's lens and HUD) and the finisher arms again from the catch
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: prompt missed (%d), he shoves Arin off"), HammerFinisher.Fails);
		TArray<USkeletalMeshComponent*> Bodies;
		GetComponents<USkeletalMeshComponent>(Bodies);
		for (USkeletalMeshComponent* B : Bodies) LG::ShowSlots(B, { TEXT("M04_Hammer_skin04") }, true);
		bV3HammerLate = false;
		if (A) A->ShowFinisherHammer(false);
		EndFinisherV3(A, false);
		LGAnim::Play(this, TEXT("Foe_Strike"), 1.f);
		if (A)
		{
			const FVector Away = (A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			A->LaunchCharacter(Away * 650.f + FVector(0, 0, 220.f), true, true);
			A->GetHealth()->ApplyDamage(H::ShoveDamage(A->GetHealth()->GetHealth(), A->GetHealth()->GetMaxHealth()));
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.4f);
		}
		LGAudio::Event(this, TEXT("hammer.impact"), Haft, 0.8f, TEXT("finisher shove"));
		if (FX) FX->Spawn(TEXT("shockwave"), GetActorLocation(), GetActorRotation(), 0.5f, 0.8f);
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
			P->Toast(HammerFinisher.StrikeAlone() ? TEXT("Close in again: one tap takes it") : TEXT("He throws you off. Close in again"), ULGProgressSubsystem::Ember, 2.4f);
		break;
	}
	default:
		break;
	}
}

void ALGEnemy::TickFinisherV3(ALGCharacter* A, float Real, float Dt)
{
	const H::EPhase P0 = HammerFinisher.Phase;
	const float T0 = HammerFinisher.T;
	// the swap's second half: Veyr's hammer goes once Arin's has a scene proxy (it is drawn), never before
	if (bV3HammerLate && A && A->GetHammerMesh() && A->GetHammerMesh()->IsVisible() && A->GetHammerMesh()->GetSceneProxy()) HideOwnHammerV3();
	const H::EEvent E = HammerFinisher.Tick(Real, Dt);
	if (E != H::EEvent::None) FinisherBeat(E);
	if (!bV3Scene) return; // (a miss let the scene go: the fight's lens and the shove)
	if (!HammerFinisher.Active())
	{
		// done: the blow landed and he lies thrown; he dies where he lies, then the title card
		EndFinisherV3(A, HammerFinisher.bWon);
		return;
	}
	if (!bV3Measured)
	{
		bV3Measured = true;
		const USkeletalMeshComponent* VM = GetMesh();
		const USkeletalMeshComponent* AM = A->GetMesh();
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3 measure: Veyr actor %s scale %s mesh scale %s rel %s %s capsule %.1f; Arin actor %s mesh scale %s rel %s %s capsule %.1f; pair %.0f cm"),
			*GetActorLocation().ToCompactString(), *GetActorScale3D().ToCompactString(), *VM->GetComponentScale().ToCompactString(), *VM->GetRelativeLocation().ToCompactString(), *VM->GetRelativeRotation().ToCompactString(), GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
			*A->GetActorLocation().ToCompactString(), *AM->GetComponentScale().ToCompactString(), *AM->GetRelativeLocation().ToCompactString(), *AM->GetRelativeRotation().ToCompactString(), A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), FVector::Dist2D(V3ArinAt, V3VeyrAt));
		const FTransform G = VM->GetSocketTransform(TEXT("weapon_r"));
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3 measure: weapon_r %s rot %s scale %s, its +Y %s (actor fwd %s)"), *(G.GetLocation() - GetActorLocation()).ToCompactString(), *G.Rotator().ToCompactString(), *G.GetScale3D().ToCompactString(), *G.GetUnitAxis(EAxis::Y).ToCompactString(), *GetActorForwardVector().ToCompactString());
		for (const TCHAR* B : { TEXT("pelvis"), TEXT("head"), TEXT("hand_r"), TEXT("hand_l"), TEXT("weapon_r"), TEXT("foot_r") })
			UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3 measure: Veyr %s at %s; Arin %s at %s"), B, *(VM->GetBoneIndex(B) != INDEX_NONE ? VM->GetBoneLocation(B) - GetActorLocation() : FVector::ZeroVector).ToCompactString(),
				B, *(AM->GetBoneIndex(B) != INDEX_NONE ? AM->GetBoneLocation(B) - A->GetActorLocation() : FVector::ZeroVector).ToCompactString());
	}
	// time: whole, from the catch to his fall (no slow motion, no hit-stop: the scene never waits). Only a dilation
	// someone else left on is undone here
	if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Release(A, this);
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(this), 1.f, 0.01f)) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	// and the scene's clock is his third phase's, however the scene began. A hit-stop that ends leaves him at 1, and TickBossMoves, which puts
	// his pace back, does not run in here: begun on that tick (19 of 60 runs) the whole scene ran at 1, the leap a third longer and each blow of
	// the beatdown counted a tenth of a second after the hammer had met him (H::PoundClipHitAt was read at 1.3)
	CustomTimeDilation = LGCore::BossMoves::SpeedScale(3);
	// the blow lands (not yet his death: he is thrown first and dies where he falls, EndFinisherV3)
	if (HammerFinisher.Phase == H::EPhase::Won && (P0 != H::EPhase::Won || T0 < H::V3KillAt) && HammerFinisher.T >= H::V3KillAt)
	{
		const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("crack"), Feet, GetActorRotation(), 1.f, 2.2f);
			FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 1.f, 1.8f);
			// (where the head meets him, not at his middle: the head is the grip bone's -Y end, 169 cm of the mesh from it)
			FVector Blow = GetActorLocation() + FVector(0, 0, 120.f);
			if (A && A->GetHammerMesh()) Blow = A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r")).TransformPosition(FVector(0.f, -150.f, 0.f));
			// (and on the lens's side of him: at the head itself it burst inside his chest, behind his own body: run f11)
			if (bV3CamOn) Blow += (V3CamPos - Blow).GetSafeNormal() * 90.f;
			FX->Spawn(TEXT("veyrHit"), Blow, GetActorRotation(), 1.f, 3.f);
			FX->Spawn(TEXT("hit"), Blow, (-V3Axis).Rotation(), 1.f, 3.2f);
			FX->SpawnHit(StaticEnum<ELGFoeKind>()->GetNameStringByValue(static_cast<int64>(Kind)), this, Blow, -V3Axis, 1.f, GetActorScale3D().Z);
			// (no flash of FIRE's additive sphere here: at any size and strength it drew as a ball in front of him, runs f13 to
			// f15. The blow is its sparks, the snow thrown up at his feet, the stop and the shake)
		}
		LGAudio::Event(this, TEXT("hammer.slam"), Feet, 1.f, TEXT("finisher kill"));
		V3ShakeT = 0.f; V3ShakeAmp = 26.f; V3ShakeDir = (-V3Axis * 0.6f + FVector(0, 0, -0.8f)).GetSafeNormal();
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: the blow with his own hammer"));
	}
	// he lands on his back: the snow goes up where he hits it, and the ground answers
	if (HammerFinisher.Phase == H::EPhase::Won && P0 == H::EPhase::Won && T0 < H::V3LandAt && HammerFinisher.T >= H::V3LandAt)
	{
		FVector Land = GetMesh()->GetBoneLocation(TEXT("pelvis"));
		Land.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("shockwave"), Land, GetActorRotation(), 1.f, 2.4f);
			FX->Spawn(TEXT("crack"), Land, GetActorRotation(), 1.f, 1.6f);
		}
		V3ShakeT = 0.f; V3ShakeAmp = 12.f; V3ShakeDir = FVector(0, 0, -1);
	}
	// the hammer comes down to the fight's size as he swings it up out of the rip (to his own only after the scene)
	if (HammerFinisher.Phase == H::EPhase::Spin && HammerFinisher.bSwapped && P0 == H::EPhase::Spin && T0 < H::V3ShrinkAt && HammerFinisher.T >= H::V3ShrinkAt)
	{
		A->SettleHammerGrip(H::V3ShrinkSeconds);
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>(); FX && A->GetHammerMesh())
			FX->Spawn(TEXT("veyrHit"), A->GetHammerMesh()->GetSocketLocation(TEXT("weapon_r")), A->GetActorRotation(), 0.7f, 0.8f);
		LGAudio::Event(this, TEXT("hammer.whoosh"), A->GetActorLocation() + FVector(0, 0, 120.f), 0.9f, TEXT("hammer taken"));
	}
	// the clips: each body's cue for the beat (a loop is started again if anything cut it)
	{
		const H::Cue3 C = H::CueV3(HammerFinisher);
		// (anything else that takes the body's slot is answered at once: a hit reaction still ending on Arin, or Veyr's
		// own move letting go, cut the catch a third of a second in and left the two of them standing until the struggle:
		// runs f4 and f6. A cut clip starts again from where the beat is)
		const float At = HammerFinisher.T;
		// (a blow of the beatdown that is not the last before the kill holds its last frame, H::PoundHoldsSwing:
		// faded toward his idle as it ended, Arin popped between blows. The last hands over to the kill as it did)
		auto Cue = [At](ACharacter* Who, const char* Key, bool bLoop, FName& Was, bool bHold)
		{
			if (!Who || !Key || !*Key) return;
			const FName K(UTF8_TO_TCHAR(Key));
			const bool bNew = K != Was;
			if (bNew || !LGAnim::IsActive(Who, K))
			{
				const float Len = H::V3ClipSeconds(Key);
				const float From = bNew || bLoop ? 0.f : FMath::Clamp(At, 0.f, FMath::Max(0.f, Len - 0.03f));
				const float Rate = LGAnim::Play(Who, K, Len, From);
				if (Rate <= 0.f) { UE_LOG(LogLastGod, Warning, TEXT("Veyr finisher v3: no clip %s on %s"), *K.ToString(), *Who->GetName()); }
				else
				{
					if (!bNew) { UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: %s was cut on %s %.2f s in; started again from there"), *K.ToString(), *Who->GetName(), At); }
					if (bHold) LGAnim::HoldEnd(Who, K);
					// (the hammer's blows play over their played length, so the montage runs at the blow's Rate
					// when the clip is as long as it was keyed; any other length and the core's landings miss the body's)
					if (const float Want = H::V3ClipRate(Key); Want > 0.f && FMath::Abs(Rate - Want) > 0.03f * Want)
						UE_LOG(LogLastGod, Warning, TEXT("Veyr finisher v3: %s plays at %.2f, the core times it at %.2f (its clip is not the keyed length)"), *K.ToString(), Rate, Want);
				}
				Was = K;
			}
		};
		Cue(A, C.Arin, C.bLoop, V3ArinKey, HammerFinisher.PoundHoldsSwing());
		Cue(this, C.Veyr, C.bLoop, V3VeyrKey, false);
		// the killing blow: both bodies held where the scene's clock is (H::V3KillPace), whatever pace each of them runs at
		if (HammerFinisher.Phase == H::EPhase::Won)
			for (ACharacter* Who : { static_cast<ACharacter*>(A), static_cast<ACharacter*>(this) })
				LGAnim::Pose(Who, Who == this ? V3VeyrKey : V3ArinKey, At / H::V3WonClipSeconds);
	}
	// the line: Veyr held where the catch found him, driven back by the rip and the blow; Arin warped onto the catch
	// point as the slam falls, then held, stepping as his clips step
	{
		// (beaten down through the beatdown: doubled over, drawn in and sunk until his head hangs where the hammer lands)
		const float BackKeyed = H::V3VeyrBack(HammerFinisher) + H::V3VeyrSlide(HammerFinisher);
		const float Back = FMath::Min(BackKeyed, V3BackRoom); // (never into the scenery behind him)
		// (with scenery close behind him he could not be driven the keyed distance back, and the beatdown found him
		// up to a metre nearer Arin than its blows are keyed for. What he cannot give, Arin gives: through the beatdown
		// Arin stands that much further back, so the two are the keyed distance apart wherever the finisher began. Held
		// as it is through the killing blow, whose throw is cut short by the same scenery)
		// (measured without a blow's knock: the knock is his alone, and with a wall at his back Arin would skate back for
		// it; and eased, so the little drive of each blow does not step Arin. the knock runs on KnockT, so that
		// a chained blow does not cut it)
		if (HammerFinisher.Phase == H::EPhase::Pound)
		{
			H::Finisher Steady = HammerFinisher;
			Steady.KnockT = -1.f;
			const float BackSteady = H::V3VeyrBack(Steady) + H::V3VeyrSlide(Steady);
			V3PairFix = FMath::FInterpTo(V3PairFix, H::PoundPairFix(BackSteady, V3BackRoom) * H::V3BowWeight(HammerFinisher), Dt, 12.f);
		}
		else if (HammerFinisher.Phase != H::EPhase::Won) V3PairFix = 0.f;
		const float Fwd = H::V3ArinFwd(HammerFinisher) - V3PairFix;
		FVector V = V3VeyrAt - V3Axis * Back;
		V.Z = GetActorLocation().Z;
		SetActorLocation(V, false);
		SetActorRotation(FRotator(0.f, V3Axis.Rotation().Yaw + H::V3VeyrYaw, 0.f));
		GetCharacterMovement()->StopMovementImmediately();
		V3Warp = FMath::Min(1.f, V3Warp + Dt / 0.3f);
		const FVector Want = V3ArinAt - V3Axis * Fwd;
		FVector At = FMath::Lerp(A->GetActorLocation(), Want, Smooth(V3Warp) >= 0.999f ? 1.f : FMath::Min(1.f, Dt * 12.f + Smooth(V3Warp) * 0.25f));
		At.Z = A->GetActorLocation().Z;
		// (swept: the pair's mark beside a rock never draws him into it)
		LGSolid::SweepTo(A, At, nullptr, this);
		A->SetActorRotation(FRotator(0.f, (-V3Axis).Rotation().Yaw + H::V3ArinYaw, 0.f));
		A->GetCharacterMovement()->StopMovementImmediately();
		if (AController* C = A->GetController()) C->SetControlRotation(FRotator(-8.f, (-V3Axis).Rotation().Yaw, 0.f));
	}
	// one floor under the two of them. The clips were keyed on a flat floor; in the village's snow Veyr stood on a rise
	// half a metre above Arin and the haft hung that far over Arin's hands. Through the grapple his body rides at Arin's
	// ground (sunk into a rise, lifted over a dip); once the hammer has left his hands he is let back onto his own
	if (GetMesh() && A->GetMesh())
	{
		float W = 1.f;
		if (HammerFinisher.Phase == H::EPhase::Catch) W = Smooth(HammerFinisher.T / 0.3f);
		else if (HammerFinisher.Phase == H::EPhase::Spin) W = HammerFinisher.bSwapped ? 1.f - Smooth((HammerFinisher.T - H::V3SwapAt) / 0.5f) : 1.f;
		else if (HammerFinisher.Phase == H::EPhase::Won || HammerFinisher.Phase == H::EPhase::Pound || (HammerFinisher.Phase == H::EPhase::Spin && HammerFinisher.bTapOpen)) W = 0.f;
		const float Mine = static_cast<float>(GetMesh()->GetComponentLocation().Z) - V3Sink;
		const float Want = FMath::Clamp(static_cast<float>(A->GetMesh()->GetComponentLocation().Z) - Mine, -90.f, 45.f) * W;
		SetV3Sink(FMath::Lerp(V3Sink, Want - H::V3VeyrSink(HammerFinisher), FMath::Min(1.f, Real * 14.f)));
	}
	if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(0.5f);
	FinisherHandsV3(A);
	FinisherCameraV3(A, Real);
	QAFinisherFrame(true);
#if !UE_BUILD_SHIPPING
	// (QA, the beatdown: every frame of it, the hammer's head and his body's bones in the pair's frame: cm from Arin toward
	// him, to Arin's right, over Arin's middle. The times in LGCore::Hammer::PoundClipHitAt and the helm's offsets,
	// PoundHelmBack and PoundHelmUp, were read from this)
	if (CVarV3Log.GetValueOnGameThread() && (HammerFinisher.Phase == H::EPhase::Pound || HammerFinisher.Phase == H::EPhase::Won) && A->GetHammerMesh() && GetMesh())
	{
		const FVector O = A->GetActorLocation(), X = -V3Axis, Y = FVector::CrossProduct(FVector::UpVector, X);
		auto In = [&](const FVector& P) { const FVector D = P - O; return FVector(FVector::DotProduct(D, X), FVector::DotProduct(D, Y), D.Z); };
		const FVector Hd = In(A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r")).TransformPosition(FVector(0.f, -150.f, 0.f)));
		const FVector Mk = In(V3HeadPoint());
		UE_LOG(LogLastGod, Log, TEXT("V3POUND%s blow %d swing %d landed %d T %.3f: hammer head %.0f %.0f %.0f; his head %.0f %.0f %.0f; down %.2f sink %.0f apart %.0f fix %.0f"), HammerFinisher.Phase == H::EPhase::Won ? TEXT(" won") : TEXT(""), HammerFinisher.BlowIx + 1, HammerFinisher.bSwing ? 1 : 0, HammerFinisher.bLanded ? 1 : 0, HammerFinisher.T,
			Hd.X, Hd.Y, Hd.Z, Mk.X, Mk.Y, Mk.Z, H::V3BowWeight(HammerFinisher), V3Sink, FVector::Dist2D(A->GetActorLocation(), GetActorLocation()), V3PairFix);
		static int32 Dumped = 0;
		// (bowed, before the second blow lands: between the two blows, or in its wind-up when it was chained, 1.0.48)
		if (HammerFinisher.Phase == H::EPhase::Pound && H::V3BowWeight(HammerFinisher) >= 1.f && (!HammerFinisher.bSwing || !HammerFinisher.bLanded) && HammerFinisher.BlowIx == 1 && Dumped < 2)
		{
			++Dumped;
			for (int32 B = 0; B < GetMesh()->GetNumBones(); ++B)
			{
				const FVector P = In(GetMesh()->GetBoneLocation(GetMesh()->GetBoneName(B)));
				UE_LOG(LogLastGod, Log, TEXT("V3BONE %s %.0f %.0f %.0f"), *GetMesh()->GetBoneName(B).ToString(), P.X, P.Y, P.Z);
			}
		}
	}
	if (CVarV3Log.GetValueOnGameThread() && (GFrameCounter % 10) == 0 && A->GetMesh())
	{
		const bool bHis = !HammerFinisher.HammerWithArin() || !A->GetHammerMesh();
		const FTransform G = bHis ? GetMesh()->GetSocketTransform(TEXT("weapon_r")) : A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r"));
		const FVector Ax = G.GetUnitAxis(EAxis::Y);
		auto Off = [&](const TCHAR* Bone, float& Along)
		{
			const FVector D = A->GetMesh()->GetBoneLocation(Bone) - G.GetLocation();
			Along = static_cast<float>(FVector::DotProduct(D, Ax));
			return static_cast<float>((D - Ax * Along).Size());
		};
		float AlongR = 0.f, AlongL = 0.f;
		const float OffR = Off(TEXT("hand_r"), AlongR), OffL = Off(TEXT("hand_l"), AlongL);
		UE_LOG(LogLastGod, Log, TEXT("V3LOG %s phase %d step %d T %.2f: wrists off the haft R %.0f cm (%.0f along) L %.0f cm (%.0f along), %s hammer scale %.2f; feet Arin %.0f Veyr %.0f (carried %.0f); apart %.0f; lens %.0f cm fov %.0f"),
			*V3ArinKey.ToString(), static_cast<int32>(HammerFinisher.Phase), HammerFinisher.Step, HammerFinisher.T, OffR, AlongR, OffL, AlongL, bHis ? TEXT("his") : TEXT("Arin's"), G.GetScale3D().Z,
			A->GetMesh()->GetComponentLocation().Z, GetMesh()->GetComponentLocation().Z, V3Sink,
			FVector::Dist2D(A->GetActorLocation(), GetActorLocation()), FVector::Dist(V3CamPos, V3CamLook), V3CamFov);
		const FVector Fwd = -V3Axis, Left = -FVector::CrossProduct(FVector::UpVector, Fwd);
		const FVector Pel = A->GetMesh()->GetBoneLocation(TEXT("pelvis")), HR = A->GetMesh()->GetBoneLocation(TEXT("hand_r")), HL = A->GetMesh()->GetBoneLocation(TEXT("hand_l"));
		const ULGAnimInstance* AI = Cast<ULGAnimInstance>(A->GetMesh()->GetAnimInstance());
		UE_LOG(LogLastGod, Log, TEXT("V3LOG2 %s T %.2f: haft +Y theta %.0f phi %.0f (fwd %.2f left %.2f up %.2f); hand_r fwd %.0f left %.0f up %.0f cm; hand_l fwd %.0f left %.0f up %.0f; carry %.2f %.2f grip turn %.2f %.2f grip %.2f"),
			*V3ArinKey.ToString(), HammerFinisher.T, FMath::RadiansToDegrees(FMath::Atan2(Ax.Z, FVector::DotProduct(Ax, Fwd))), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Ax, Left), -1.0, 1.0))),
			FVector::DotProduct(Ax, Fwd), FVector::DotProduct(Ax, Left), Ax.Z,
			FVector::DotProduct(HR - Pel, Fwd), FVector::DotProduct(HR - Pel, Left), HR.Z - (A->GetActorLocation().Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
			FVector::DotProduct(HL - Pel, Fwd), FVector::DotProduct(HL - Pel, Left), HL.Z - (A->GetActorLocation().Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
			AI ? AI->CarryWanted[0] : -1.f, AI ? AI->CarryWanted[1] : -1.f, AI ? AI->GripAxisWeight[0] : -1.f, AI ? AI->GripAxisWeight[1] : -1.f, AI ? AI->Grip : -1.f);
	}
#endif
}

void ALGEnemy::QAFinisherFrame(bool bScene)
{
#if !UE_BUILD_SHIPPING
	// QA (-devFinisherFrames=<dir>): every frame of the finisher and the 5 s after it, numbered PNGs (a 30 fps capture of
	// the bot's run is the quality gate's clip and frame sheet). Once a frame: the scene's tick asks, and Arin's does
	// through the hit-stops and after Veyr is dead
	static FString Dir;
	static bool bRead = false;
	static int32 No = 0, After = 0;
	static uint64 Last = 0;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devFinisherFrames="), Dir); }
	if (Dir.IsEmpty()) return;
	if (bScene) After = 150;
	else if (After <= 0) return;
	if (Last == GFrameCounter) return;
	Last = GFrameCounter;
	if (!bScene) --After;
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("f%05d.png"), No++)), true, false);
#endif
}

void ALGEnemy::FinisherHandsV3(ALGCharacter* A)
{
	ULGAnimInstance* Anim = A && A->GetMesh() ? Cast<ULGAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr;
	if (!Anim) return;
	const H::EPhase P = HammerFinisher.Phase;
	// on Veyr's haft from the catch to the rip's swap; on his own hammer's haft after (the left hand: the right holds it)
	const bool bOnHis = !HammerFinisher.HammerWithArin() && ((P == H::EPhase::Catch && HammerFinisher.T >= H::V3CatchAt - 0.05f) || P == H::EPhase::Prompt || P == H::EPhase::Beat || P == H::EPhase::Spin);
	const bool bOnMine = HammerFinisher.HammerWithArin() && P != H::EPhase::Won;
	const float Want = CVarV3Hands.GetValueOnGameThread() == 0 ? 0.f : (bOnHis || bOnMine) ? 1.f : 0.f;
	const FTransform& CT = A->GetMesh()->GetComponentTransform();
	const FVector Chest = A->GetActorLocation() + FVector(0, 0, 60.f);
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		FVector Grip = FVector::ZeroVector;
		if (bOnHis) Grip = HaftPoint(GetMesh(), Hand == 0 ? H::V3ArinGripR : H::V3ArinGripL);
		else if (bOnMine && Hand == 1 && A->GetHammerMesh()) Grip = A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r")).TransformPosition(FVector(0.f, A->HammerGripL(), 0.f));
		if (Grip.IsZero() || Want <= 0.f)
		{
			Anim->FinWant[Hand] = 0.f;
			continue;
		}
		// the wrist a palm's length back from the grip, toward his chest (the fist closes round the haft)
		const FVector Wrist = Grip + (Chest - Grip).GetSafeNormal() * H::V3PalmCm * A->GetMesh()->GetComponentScale().Z;
		const FName Sh = Hand == 0 ? FName(TEXT("upperarm_r")) : FName(TEXT("upperarm_l"));
		const FVector Shoulder = A->GetMesh()->GetBoneLocation(Sh);
		const FVector Out = A->GetActorRightVector() * (Hand == 0 ? 1.f : -1.f);
		const FVector Pole = (Shoulder + Wrist) * 0.5f + Out * 45.f - FVector(0, 0, 25.f);
		Anim->FinWristCS[Hand] = CT.InverseTransformPosition(Wrist);
		Anim->FinPoleCS[Hand] = CT.InverseTransformPosition(Pole);
		Anim->FinWant[Hand] = Want;
		// the knuckles along the haft
		const FVector Axis = bOnHis ? GetMesh()->GetSocketTransform(TEXT("weapon_r")).GetUnitAxis(EAxis::Y) : A->GetHammerMesh()->GetSocketTransform(TEXT("weapon_r")).GetUnitAxis(EAxis::Y);
		Anim->FinAxisCS[Hand] = CT.InverseTransformVectorNoScale(Hand == 0 ? Axis : -Axis);
	}
}

void ALGEnemy::FinisherCameraV3(ALGCharacter* A, float Real)
{
	APlayerController* PC = A ? Cast<APlayerController>(A->GetController()) : nullptr;
	if (!PC || CVarV3Cam.GetValueOnGameThread() == 0) return;
	if (!V3Cam)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		V3Cam = GetWorld()->SpawnActor<ACameraActor>(SP);
		if (!V3Cam) return;
		V3Cam->GetCameraComponent()->bConstrainAspectRatio = false;
		bool bFill = true;
#if PLATFORM_ANDROID || PLATFORM_IOS
		// (a movable point light costs the mobile renderer its light grid, LGComboComponent::SpawnFlash: none on a phone.
		// A runtime test, as there, so a Development library does not call the code below unreachable)
		bFill = !FApp::IsGame();
#endif
		if (UPointLightComponent* P = bFill ? NewObject<UPointLightComponent>(V3Cam, TEXT("V3Fill")) : nullptr)
		{
			P->SetupAttachment(V3Cam->GetRootComponent());
			P->SetRelativeLocation(FVector(-40.f, 0.f, 160.f)); // (above the lens: a face lit from over the camera, not flat on)
			P->SetIntensityUnits(ELightUnits::Candelas);
			P->SetIntensity(0.f);
			P->SetAttenuationRadius(1700.f);
			P->SetLightColor(FLinearColor(1.f, 0.93f, 0.84f));
			P->SetCastShadows(false);
			P->RegisterComponent();
			V3Fill = P;
		}
	}
	if (V3Fill) V3Fill->SetIntensity(FMath::Max(0.f, CVarV3Fill.GetValueOnGameThread()));
	const H::Cue3 C = H::CueV3(HammerFinisher);
	const int32 Shot = static_cast<int32>(C.Shot);
	const bool bCut = Shot != V3Shot && (C.Shot == H::EShot3::Catch || C.Shot == H::EShot3::Kill || !bV3CamOn);
	if (Shot != V3Shot) { V3Shot = Shot; V3ShotT = 0.f; }
	V3ShotT += Real;
	// the pair's frame: O between their feet, X from Arin to Veyr, Y to Arin's right
	const FVector VA = GetActorLocation(), AA = A->GetActorLocation();
	const float Ground = AA.Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector X = (VA - AA).GetSafeNormal2D();
	const FVector Y = FVector::CrossProduct(FVector::UpVector, X);
	const float D = FMath::Max(150.f, static_cast<float>(FVector::Dist2D(VA, AA)));
	const float S = 1.f; // (the shots are in real cm)
	const FVector O(0.5f * (VA.X + AA.X), 0.5f * (VA.Y + AA.Y), Ground);
	// (the kill's lens on the kill's own clock, so it draws back with the blow)
	H::Shot3 K = H::V3ShotParams(C.Shot, C.Shot == H::EShot3::Kill ? HammerFinisher.T : V3ShotT, D / FMath::Max(0.1f, S));
	// (the parameters are in the clips' units: scaled by Veyr's size)
	const float Yaw = FMath::DegreesToRadians(K.Yaw);
	const FVector Dir = X * FMath::Cos(Yaw) + Y * (FMath::Sin(Yaw) * V3Side);
	FVector Pos = O + X * (K.Along * S) + Dir * (K.Dist * S) + FVector(0, 0, K.Height * S);
	FVector Aim = O + X * (K.LookAlong * S) + FVector(0, 0, K.LookHeight * S);
	// (the kill: the look point rides half way with his thrown body, so the launch and the fall stay in the frame)
	if (C.Shot == H::EShot3::Kill && GetMesh() && GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE && A->GetMesh())
		Aim = FMath::Lerp(Aim, (GetMesh()->GetBoneLocation(TEXT("pelvis")) + A->GetMesh()->GetBoneLocation(TEXT("head"))) * 0.5, 0.5);
	// (the kill: nothing may stand between the lens and the giant as he falls. Thrown, he came down behind the arch's
	// pillar and lay half hidden by it to the scene's end: runs f15 and f16. Where the view of him or of Arin is blocked
	// the lens trucks along the pair's line to the nearest place that sees them both, and stays there: one move a scene,
	// since run f17 went out, back and out again inside two seconds as he tumbled past a snow bank)
	if (C.Shot == H::EShot3::Kill && HammerFinisher.Phase == H::EPhase::Won && HammerFinisher.T >= H::V3KillAt && GetMesh() && A->GetMesh() && GetMesh()->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGV3Kill), false, this);
		Q.AddIgnoredActor(A);
		const FCollisionObjectQueryParams World(ECC_WorldStatic);
		const FVector Him = GetMesh()->GetBoneLocation(TEXT("pelvis")) + FVector(0, 0, 90.f), Me = A->GetMesh()->GetBoneLocation(TEXT("head"));
		auto Sees = [&](const FVector& P)
		{
			FHitResult Hit;
			if (GetWorld()->SweepSingleByObjectType(Hit, Him, P, FQuat::Identity, World, FCollisionShape::MakeSphere(30.f), Q) && !Hit.bStartPenetrating) return false;
			return !GetWorld()->LineTraceSingleByObjectType(Hit, Me, P, World, Q);
		};
		if (V3KillTruck == 0.f && !Sees(Pos))
			for (const float Try : { 220.f, -220.f, 440.f, -440.f, 660.f })
				if (Sees(Pos + X * Try))
				{
					UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: the kill's lens trucks %.0f cm along the pair's line to see past what stood before him, %.2f s into the blow"), Try, HammerFinisher.T);
					V3KillTruck = Try;
					break;
				}
		Pos += X * V3KillTruck;
	}
	// the lens stays out of the arena: above the ground under it, and pulled in toward the pair (the view widened to keep
	// the framing) when a wall, a rock or a rise in the ground stands between
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGV3Lens), false, this);
		Q.AddIgnoredActor(A);
		const FCollisionObjectQueryParams World(ECC_WorldStatic);
		FHitResult Hit;
		// (pulled in before it is lifted: lifted first, a lens over rising ground climbed the slope and looked down on them)
		const FVector From = Aim + FVector(0, 0, 60.f);
		const float Full = static_cast<float>(FVector::Dist(From, Pos));
		if (Full > 150.f && GetWorld()->SweepSingleByObjectType(Hit, From, Pos, FQuat::Identity, World, FCollisionShape::MakeSphere(22.f), Q) && !Hit.bStartPenetrating)
		{
			const float Got = FMath::Clamp(Hit.Distance - 8.f, 150.f, Full);
			Pos = From + (Pos - From) * (Got / Full);
			K.Fov = FMath::Clamp(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(K.Fov) * 0.5f) * Full / Got)), K.Fov, 92.f);
		}
		if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(Pos.X, Pos.Y, Pos.Z + 300.f), FVector(Pos.X, Pos.Y, Pos.Z - 80.f), World, Q))
			Pos.Z = FMath::Max(Pos.Z, Hit.ImpactPoint.Z + 40.f);
	}
	// a struggle's tremor and each impact's kick, along the blow
	V3ShakeT += Real;
	FVector Kick = V3ShakeDir * V3ShakeAmp * FMath::Exp(-V3ShakeT / 0.12f) * FMath::Cos(V3ShakeT * 2.f * PI * 13.f);
	if (C.Shot == H::EShot3::Struggle || C.Shot == H::EShot3::Tug)
	{
		const double Tm = GetWorld()->GetRealTimeSeconds();
		Kick += FVector(FMath::Sin(Tm * 31.f) * 0.7f, FMath::Sin(Tm * 27.f + 1.f) * 0.7f, FMath::Sin(Tm * 23.f + 2.f) * 1.2f);
	}
	Pos += Kick;
	if (bCut || !bV3CamOn) { V3CamPos = Pos; V3CamLook = Aim; V3CamFov = K.Fov; }
	else
	{
		const float Ease = 1.f - FMath::Exp(-Real * 5.f);
		V3CamPos = FMath::Lerp(V3CamPos, Pos, Ease);
		V3CamLook = FMath::Lerp(V3CamLook, Aim, Ease);
		V3CamFov = FMath::Lerp(V3CamFov, K.Fov, Ease);
	}
	V3Cam->SetActorLocationAndRotation(V3CamPos, FRotator((V3CamLook - V3CamPos).Rotation().Pitch, (V3CamLook - V3CamPos).Rotation().Yaw, 0.f));
	V3Cam->GetCameraComponent()->SetFieldOfView(V3CamFov);
	if (!bV3CamOn)
	{
		PC->SetViewTargetWithBlend(V3Cam.Get(), 0.f);
		bV3CamOn = true;
	}
}

void ALGEnemy::HideOwnHammerV3()
{
	bV3HammerLate = false;
	TArray<USkeletalMeshComponent*> Bodies;
	GetComponents<USkeletalMeshComponent>(Bodies);
	for (USkeletalMeshComponent* B : Bodies) LG::ShowSlots(B, { TEXT("M04_Hammer_skin04") }, false);
}

void ALGEnemy::EndFinisherV3(ALGCharacter* A, bool bWon)
{
	if (!bV3Scene) return;
	bV3Scene = false;
	// (the scene over with the swap's second half still owed: won, the hammer is Arin's and Veyr falls without it)
	if (bV3HammerLate) { if (bWon) HideOwnHammerV3(); bV3HammerLate = false; }
	SceneClips(this, false);
	SceneClips(A, false);
	if (bFinisherSlowed || !FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(this), 1.f)) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	bFinisherSlowed = false;
	if (ULGAnimInstance* Anim = A && A->GetMesh() ? Cast<ULGAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr)
		for (int32 Hand = 0; Hand < 2; ++Hand) Anim->FinWant[Hand] = 0.f;
	if (A)
	{
		if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && bV3CamOn)
		{
			PC->SetViewTargetWithBlend(A, bWon ? 0.6f : 0.25f);
			if (A->GetCameraRig()) A->GetCameraRig()->SetFinisherShot(0);
		}
		LGAnim::Stop(A, V3ArinKey, bWon ? 0.35f : 0.2f); // (the clips hold their last frame: none lets go by itself)
		A->GetMesh()->RemoveTickPrerequisiteActor(this);
	}
	bV3CamOn = false;
	V3Shot = 0;
	if (V3Fill) V3Fill->SetIntensity(0.f);
	// (Arin fell with it in his hands: it is the giant's again, as after a miss, not left in his fist at this size)
	if (!bWon && A && A->bHammerScene)
	{
		TArray<USkeletalMeshComponent*> Bodies;
		GetComponents<USkeletalMeshComponent>(Bodies);
		for (USkeletalMeshComponent* B : Bodies) LG::ShowSlots(B, { TEXT("M04_Hammer_skin04") }, true);
		A->ShowFinisherHammer(false);
	}
	if (!bWon) { if (A) A->SceneHands(false); V3ArinKey = V3VeyrKey = NAME_None; return; }
	// he lies where the blow threw him: the killing hit now, through the usual death (a body already lying keeps its pose)
	if (A)
	{
		A->GrantHammer(true);
		A->FinishHammerGrip();
	}
	FLGHit Hit;
	Hit.Damage = Health->GetMaxHealth() * 2.f;
	Hit.Stagger = ELGStagger::Heavy;
	Hit.Push = 0.f;
	Hit.Source = ELGSource::Heavy;
	Hit.bBreakPoise = true;
	Hit.bReact = false;
	Hit.MoveId = TEXT("HMS");
	Hit.From = A ? A->GetActorLocation() : GetActorLocation();
	Hit.Contact = GetActorLocation() + FVector(0, 0, 60.f);
	// (he dies in the pose the throw left him in: Die keeps the held frame instead of standing him back up)
	bDiesInFinisherPose = true;
	ReceiveHit(Hit);
	bDiesInFinisherPose = false;
	UE_LOG(LogLastGod, Log, TEXT("Veyr finisher v3: done; he dies where he fell (dead %d)"), IsDead() ? 1 : 0);
	if (A)
	{
		if (A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		A->StartHammerCard();
	}
	V3ArinKey = V3VeyrKey = NAME_None;
}

// ---------------- Arin's side ----------------
bool ALGCharacter::IsFinisherScene() const
{
	// (and while the hammer's title card is up after it: on the tablet the card was drawn under the touch buttons, its
	// words half covered; the buttons and the play HUD stay back until the card has gone)
	const ALGEnemy* F = FinisherFoe.Get();
	// (the Drumback's last blow is one too, two shots and nothing to press)
	const ALGDrumback* Mount = ALGDrumback::Find(GetWorld());
	return (Mount && Mount->EndsHim()) || (F && F->InFinisherScene()) || HammerCardT >= 0.f;
}

FVector ALGEnemy::V3HeadPoint() const
{
	if (!GetMesh() || GetMesh()->GetBoneIndex(TEXT("head")) == INDEX_NONE) return GetActorLocation() + FVector(0, 0, 150.f);
	const float W = H::V3BowWeight(HammerFinisher);
	return GetMesh()->GetBoneLocation(TEXT("head")) - V3Axis * (H::PoundHelmBack * W) + FVector(0, 0, H::PoundHelmUp * W);
}

void ALGEnemy::SetV3Sink(float Cm)
{
	if (!GetMesh()) return;
	if (!bV3MeshAt) { V3MeshAt = GetMesh()->GetRelativeLocation(); bV3MeshAt = true; }
	V3Sink = Cm;
	GetMesh()->SetRelativeLocation(V3MeshAt + FVector(0, 0, Cm / FMath::Max(0.1, GetActorScale3D().Z)));
}

void ALGCharacter::SceneHands(bool bEmpty)
{
	if (Tethers) Tethers->SetTethersVisible(!bEmpty && bTethersUnlocked && !bHammerOut);
}

void ALGCharacter::ShowFinisherHammer(bool bOn, const FTransform* World)
{
	if (!bOn)
	{
		bHammerFinGrip = bHammerScene = false;
		HammerSettleT = -1.f;
		HammerFight = 0.f;
		CarryHammer(-1.f);
		return;
	}
	BuildHammerMesh();
	if (!HammerMesh) return;
	bHammerFinGrip = bHammerScene = true;
	HammerSettleT = -1.f;
	HammerFight = 0.f;
	CarryHammer(-1.f); // (into his hand's socket before the grip is measured)
	if (Tethers) Tethers->SetTethersVisible(false);
	// where Veyr's grip bone was, held in Arin's right hand from now on, at Veyr's size until the kill is done
	const USkeletalMesh* M = HammerMesh->GetSkeletalMeshAsset();
	FTransform GripRef = FTransform::Identity;
	if (M)
	{
		const FReferenceSkeleton& Ref = M->GetRefSkeleton();
		for (int32 B = Ref.FindBoneIndex(TEXT("weapon_r")); B != INDEX_NONE; B = Ref.GetParentIndex(B)) GripRef = GripRef * Ref.GetRefBonePose()[B];
		GripRef.SetScale3D(FVector::OneVector);
	}
	if (World)
	{
		const float S = static_cast<float>(World->GetScale3D().Z);
		HammerFinScale = S;
		// the component's world transform that puts its grip bone on World: Comp = GripRef^-1 (scaled) * World
		FTransform Inv = GripRef.Inverse();
		FTransform CompWorld = FTransform(Inv.GetRotation(), Inv.GetLocation() * S) * FTransform(World->GetRotation(), World->GetLocation());
		const FTransform Hand = GetMesh()->GetSocketTransform(HammerMesh->GetAttachSocketName());
		const FTransform HandNoScale(Hand.GetRotation(), Hand.GetLocation());
		HammerFinRel = CompWorld.GetRelativeTransform(HandNoScale);
	}
	PlaceHammer();
	HammerMesh->SetVisibility(true);
	UE_LOG(LogLastGod, Log, TEXT("Hammer: in Arin's hands at the swap (scale %.2f)"), HammerFinScale);
}
