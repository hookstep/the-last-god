// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGChapterBot.h"
#include "LGLaterOpen.h"
#include "LGFaceComponent.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGMardunFight.h"
#include "LGCore/LGThornFight.h"
#include "LGCore/LGBotEyes.h"
#include "LGAttackTokenSubsystem.h"
#include "LGFoes.h"
#include "LGPacks.h"
#include "LastGod.h"
#include "LGCameraGuard.h"
#include "LGChapter.h"
#include "LGComboComponent.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHUD.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGMandirRuntime.h"
#include "LGPuzzle.h"
#include "LGPuzzleBook.h"
#include "LGRuleName.h"
#include "LGSave.h"
#if !UE_BUILD_SHIPPING
#include "LGCore/LGFall.h"
#include "LGPlayBounds.h"
#include "LGSolid.h"
#include "LGTouch.h"
#include "Engine/OverlapResult.h"
#endif

#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FLGChapterBot::FLGChapterBot(ALGGameMode* InMode, const FString& InDir) : Mode(InMode), Dir(InDir)
{
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Map = InMode->GetWorld()->GetMapName();
	Part = UTF8_TO_TCHAR(LGCore::PartOf(TCHAR_TO_UTF8(*Map), InMode->GetChapter()).c_str());
	bShots = FParse::Param(LGLaunch::Line(), TEXT("devBotShots"));
	// (the boss frames keep the HUD: no engine debug text over it)
	if (bShots && GEngine) GEngine->bEnableOnScreenDebugMessages = false;
	if (bShots) GAreScreenMessagesEnabled = false;
	// look loop: stop after a beat (-devBotQuitAfter=<beat id>) or after N shots (-devBotMaxShots=N)
	FParse::Value(LGLaunch::Line(), TEXT("devBotQuitAfter="), QuitAfter);
	{
		FString SkillName;
		FParse::Value(LGLaunch::Line(), TEXT("devBotSkill="), SkillName);
		Profile = LGCore::BotSkill::Parse(TCHAR_TO_UTF8(*SkillName.ToLower()));
		Skill = LGCore::BotSkill::For(Profile);
		if (!FParse::Value(LGLaunch::Line(), TEXT("devBotTailMash="), TailMashWindows) && FParse::Param(LGLaunch::Line(), TEXT("devBotTailMash"))) TailMashWindows = 1;
		TailMashWindows = FMath::Max(-1, TailMashWindows);
		if (TailMashWindows >= 0) UE_LOG(LogLastGod, Log, TEXT("ChapterBot: tail masher: beats on the Thornwarden's bared tail the whole of its first %d windows, then %.0f s of each before the pull"), TailMashWindows, LGCore::ThornFight::BotMashS);
		// (round 35's knob still sets the roll rate; it wins over the profile's)
		float R = -1.f;
		if (FParse::Value(LGLaunch::Line(), TEXT("devBotRoll="), R) && R >= 0.f) Skill.RollP = R;
		// (how far off the kite bot keeps, -devBotKiteNear=5.5 -devBotKiteFar=8: where Mardun's chase calls for his wave)
		FParse::Value(LGLaunch::Line(), TEXT("devBotKiteNear="), Skill.KiteNearM);
		FParse::Value(LGLaunch::Line(), TEXT("devBotKiteFar="), Skill.KiteFarM);
	}
	FParse::Value(LGLaunch::Line(), TEXT("devBotMaxShots="), MaxShots);
	// the player-eye frames and the forced defeats
	FParse::Value(LGLaunch::Line(), TEXT("devBotEvery="), EveryStep);
	if (EveryStep > 0.f) IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("every")), true);
	FString Defeats;
	if (FParse::Value(LGLaunch::Line(), TEXT("devBotDefeat="), Defeats))
	{
		TArray<FString> Items;
		Defeats.ParseIntoArray(Items, TEXT(","));
		for (const FString& I : Items)
		{
			FString B, S;
			if (I.Split(TEXT("@"), &B, &S)) DefeatAt.Add(B, FCString::Atof(*S));
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: %s, reports in %s (lg.UE3 %d, lg.BotR5 %d, every %.2f s, %d forced defeats)"), *Part, *Dir, LGUE3::On() ? 1 : 0, LGUE3::BotOn() ? 1 : 0, EveryStep, DefeatAt.Num());
#if !UE_BUILD_SHIPPING
	// -devBotFallAt=<s>, walked off the nearest deadly drop s seconds into a boss fight
	if (FParse::Value(LGLaunch::Line(), TEXT("devBotFallAt="), FallQA.AtS) && FallQA.AtS >= 0.f)
	{
		FallQA.Phase = LGCore::BotFall::EPhase::Armed;
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: armed, %.0f s into a boss fight (-devBotFallAt)"), FallQA.AtS);
	}
#endif
}

void FLGChapterBot::OnPartEnd()
{
	Write(true);
}

void FLGChapterBot::NoteDeath()
{
	++Deaths;
	++BeatDeaths;
	// (counted by the beat he died in, kept through the respawn at an earlier beat's checkpoint)
	if (!LastBeat.IsEmpty()) ++DiedIn.FindOrAdd(LastBeat);
}

FString FLGChapterBot::BeatName() const
{
	const ALGGameMode* M = Mode.Get();
	if (!M) return FString();
	if (M->GetDirector() && M->IsDirected()) return M->GetDirector()->GetBeatId();
	return StaticEnum<ELGStage>()->GetNameStringByValue(static_cast<int64>(M->GetStage()));
}

void FLGChapterBot::Tap(ALGCharacter* A, const TCHAR* Action)
{
	A->BotPress(FName(Action));
	A->BotRelease(FName(Action));
}

// (-devBotBurnClose): the close-range burn. The bot walks up to 1.5 m of the gate (the wall's own collision keeps it
// about a metre off the nearest briar) and presses FIRE facing 70 degrees AWAY from the wall's middle, as a thumb beside the
// gate would: it burns only through the nearest-point reach and the soft aim (LGCore::BurnAim). The log line it writes is the
// QA verdict: "ChapterBot: close burn ... wall closed after: 0"
bool FLGChapterBot::CloseBurn()
{
	static const bool bOn = FParse::Param(LGLaunch::Line(), TEXT("devBotBurnClose"));
	return bOn;
}

// (-devBotThumbDown): the player who pulls on the run and never lifts the thumb. Once the ring has given way he has to
// run on at once, without lifting it. The verdict: "ChapterBot: the thumb never lifted: he runs again 0.10 s after the ring
// gave way"
bool FLGChapterBot::ThumbDown()
{
	static const bool bOn = FParse::Param(LGLaunch::Line(), TEXT("devBotThumbDown"));
	return bOn;
}

bool FLGChapterBot::ThumbRunsOn(ALGCharacter* A, float Dt)
{
	const ALGBellwardSeal* Seal = ThumbDown() && !KindlePush.IsNearlyZero() ? ALGBellwardSeal::Find(A->GetWorld()) : nullptr;
	if (!Seal || Seal->IsActive()) return false;
	A->BotMove(KindlePush);
	const float Speed = A->GetVelocity().Size2D();
	ThumbFor += Dt;
	if (Speed < 300.f && ThumbFor < 2.5f) return true;
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: the thumb never lifted: he %s %.2f s after the ring gave way (%.0f cm/s)"), Speed < 300.f ? TEXT("STILL STANDS") : TEXT("runs again"), ThumbFor, Speed);
	KindlePush = FVector2D::ZeroVector;
	return false;
}

void FLGChapterBot::FaceBeside(ALGCharacter* A, const FVector& At)
{
	const float Yaw = (At - A->GetActorLocation()).Rotation().Yaw + 70.f;
	A->SetActorRotation(FRotator(0.f, Yaw, 0.f));
}

void FLGChapterBot::LogCloseBurn(ALGCharacter* A, const FVector& At)
{
	const FVector D = (At - A->GetActorLocation()) * FVector(1, 1, 0);
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: close burn from %.0f cm of the gate's middle, facing %.0f degrees off it"), D.Size(), FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, D.Rotation().Yaw)));
}

// QA (-devBotNoLock, with -devTouch): a phone player who never taps a foe. No lock-on; with a foe about him the view
// is left to the auto camera, and he runs by the stick against it
static bool PhoneView(const ALGCharacter* A)
{
	static const bool bOn = FParse::Param(LGLaunch::Line(), TEXT("devBotNoLock"));
	return bOn && (!A || A->NearestFoe(1200.f) != nullptr);
}

void FLGChapterBot::Face(ALGCharacter* A, const FVector& At)
{
	const float Yaw = (At - A->GetActorLocation()).Rotation().Yaw;
	// (a giant: look up at it, or the frame cuts off its head)
	bool bGiant = false;
	for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It) if (It->IsBoss() && !It->IsDead() && It->IsGiant() && FVector::Dist2D(It->GetActorLocation(), At) < 300.f) bGiant = true;
	// (lg.BotR5: locked on, the lock camera keeps the view, as a player's does; the r4 bot turned it to every blow)
	const bool bLockView = LGUE3::BotOn() && (A->GetLockTarget() || PhoneView(A));
	if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && CamHold <= 0.f && !bLockView) PC->SetControlRotation(FRotator(bGiant ? 8.f : -12.f, Yaw, 0.f));
	A->SetActorRotation(FRotator(0.f, Yaw, 0.f));
}

void FLGChapterBot::MoveToward(ALGCharacter* A, const FVector& At)
{
	// the stick, relative to the view (the move input is read against the control yaw)
	const FVector To = ((At - A->GetActorLocation()) * FVector(1, 1, 0)).GetSafeNormal();
	const float Yaw = A->GetControlRotation().Yaw;
	const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector(), Right = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	A->BotMove(FVector2D(FVector::DotProduct(To, Right), FVector::DotProduct(To, Fwd)).GetSafeNormal());
}

bool FLGChapterBot::Hop(ALGCharacter* A, const FVector& Toward, float Dist)
{
	// a hop that lands in the open: toward the goal, else 40 or 80 degrees off it; the landing is traced down from 8 m
	// up, must fit Arin's capsule (FindTeleportSpot) and be in plain sight of his chest (r4 hopped him into the
	// Rimegorge's rock face five times running)
	UWorld* W = A->GetWorld();
	const FVector From = A->GetActorLocation();
	const FVector Way = (Toward - From).GetSafeNormal2D();
	for (const float Off : { 0.f, 40.f, -40.f, 80.f, -80.f })
		for (const float Len : { FMath::Min(300.f, Dist), 150.f })
		{
			FVector P = From + Way.RotateAngleAxis(Off, FVector::UpVector) * Len;
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBotHop), false, A);
			if (!W->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 800.f), P - FVector(0, 0, 3000.f), ECC_Visibility, Q)) continue;
			// (not onto a rock top or a ledge above him: the hop is a nudge past a snag; after three refused in a row it may
			// lift him up to 4 m, still only where his capsule fits)
			const bool bRelaxed = RefusedInRow >= 3;
			if (Hit.ImpactPoint.Z > From.Z + (bRelaxed ? 400.f : 120.f) || Hit.ImpactNormal.Z < 0.6f) continue;
			P.Z = Hit.ImpactPoint.Z + 100.f;
			if (!W->FindTeleportSpot(A, P, A->GetActorRotation())) continue;
			if (!bRelaxed && W->LineTraceTestByChannel(From + FVector(0, 0, 40.f), P + FVector(0, 0, 40.f), ECC_Visibility, Q)) continue;
			RefusedInRow = 0;
			A->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
			return true;
		}
	++HopsRefused;
	++RefusedInRow;
	return false;
}

float FLGChapterBot::Steer(ALGCharacter* A, const FVector& At, float StopCm, float Dt)
{
	const FVector To = (At - A->GetActorLocation()) * FVector(1, 1, 0);
	const float Dist = To.Size();
	if (Dist <= StopCm)
	{
		A->BotMove(FVector2D::ZeroVector);
		StuckFor = 0.f;
		return Dist;
	}
	if (LGUE3::BotOn() && (A->GetLockTarget() || PhoneView(A))) MoveToward(A, At);
	else
	{
		if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && CamHold <= 0.f) PC->SetControlRotation(FRotator(-12.f, To.Rotation().Yaw, 0.f));
		A->BotMove(FVector2D(0.f, 1.f));
	}
	// stuck against a rock or a wall: hop three metres on toward the goal (an assist, counted)
	const float Moved = FVector::Dist2D(A->GetActorLocation(), LastPos);
	StuckFor = Dt > 0.f && Moved / Dt < 40.f ? StuckFor + Dt : 0.f;
	// (standing still mid-blow, rolling or staggered is not being stuck: those hops were most of the gorge's fights)
	if (A->IsCinematic() || !A->IsFreeToAttack() || A->GetCombo()->IsAttacking() || (A->GetFinisherFoe() && A->GetFinisherFoe()->InFinisher())) StuckFor = 0.f;
	if (StuckFor > 1.5f)
	{
		StuckFor = 0.f;
		// (what stops him, a metre on toward the goal, so a hull that closes a path is named in the log)
		FString By = TEXT("-");
		{
			const UCapsuleComponent* Cap = A->GetCapsuleComponent();
			const FVector P0 = A->GetActorLocation() + FVector(0.f, 0.f, 10.f);
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBotStuckBy), false, A);
			if (Cap && A->GetWorld()->SweepSingleByChannel(H, P0, P0 + To.GetSafeNormal() * 100.f, FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight() - 15.f), Q) && H.GetComponent())
			{
				const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(H.GetComponent());
				By = FString::Printf(TEXT("%s %s (%s)"), H.GetActor() ? *H.GetActor()->GetName() : TEXT("-"), SM && SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : *H.GetComponent()->GetName(), H.bStartPenetrating ? TEXT("inside") : TEXT("ahead"));
			}
		}
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: stuck in %s at (%.0f, %.0f, %.0f), hop toward (%.0f, %.0f), stopped by %s"), *BeatName(), A->GetActorLocation().X, A->GetActorLocation().Y, A->GetActorLocation().Z, At.X, At.Y, *By);
		if (LGUE3::BotOn())
		{
			if (Hop(A, At, Dist)) ++Teleports;
			else
			{
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: no clear landing for the hop (%d refused); the detour, if any, is given up"), HopsRefused);
				if (Detour.IsValid()) { Used.Add(Detour.Get()); Detour.Reset(); ++LootSkipped; }
			}
		}
		else
		{
			FVector P = A->GetActorLocation() + To.GetSafeNormal() * FMath::Min(300.f, Dist);
			FHitResult Hit;
			if (A->GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 800.f), P - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic))) P.Z = Hit.ImpactPoint.Z + 100.f;
			A->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
			++Teleports;
		}
	}
	return Dist;
}

bool FLGChapterBot::LensInsideGiant(const ALGCharacter* A) const
{
	// (a giant risen beside Arin can stand where the lens is: its body then fills the frame, loops 4-5)
	APlayerController* PC = Cast<APlayerController>(A->GetController());
	if (!PC || !PC->PlayerCameraManager || FParse::Param(LGLaunch::Line(), TEXT("devBotNoHold"))) return false;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
	{
		// loop 10: a boss gone under the ice between the frame's queueing and its taking left a frame of an empty
		// lake (Mardun sinks for 2.6 s): wait for him to rise
		if (It->IsBoss() && !It->IsDead() && It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), A->GetActorLocation()) < 4500.f) { HoldWhy = TEXT("under the ice"); return true; }
		if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && It->IsGiant())
		{
			// (2.4 body radii: the cloak and shards reach ~1.4; at 4 every rise beside Arin held the frame, loop 11)
			if (FVector::Dist2D(Cam, It->GetActorLocation()) < It->GetBodyRadius() * 100.f * 2.4f && Cam.Z < It->GetActorLocation().Z + It->GetBodyHeight() * 50.f && Cam.Z > It->GetActorLocation().Z - It->GetBodyHeight() * 50.f) { HoldWhy = FString::Printf(TEXT("lens inside its body (lens %.0f cm from it, %.0f from Arin; Arin %.0f from it; lens z %.0f, its z %.0f)"), FVector::Dist2D(Cam, It->GetActorLocation()), FVector::Dist(Cam, A->GetActorLocation()), FVector::Dist2D(A->GetActorLocation(), It->GetActorLocation()), Cam.Z, It->GetActorLocation().Z); return true; }
			// loop 7: and a giant standing between the lens and Arin, or too near to be seen whole, is no frame either
			const FVector To = It->GetActorLocation() - Cam;
			const float Ahead = FVector::DotProduct(PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D(), To.GetSafeNormal2D());
			// (and whole on screen: its middle well inside the frame, its crown inside the top edge)
			FVector2D Mid, Top;
			int32 W = 0, H = 0;
			PC->GetViewportSize(W, H);
			const bool bMid = W <= 0 || (PC->ProjectWorldLocationToScreen(It->GetActorLocation(), Mid) && Mid.X > W * 0.08f && Mid.X < W * 0.92f && Mid.Y > H * 0.05f && Mid.Y < H * 0.95f);
			const bool bTop = true;
			if (To.Size2D() < It->GetBodyHeight() * 100.f * 1.2f || Ahead < 0.6f || !bMid || !bTop)
			{
				HoldWhy = FString::Printf(TEXT("%.0f cm from the lens (need %.0f), %.2f ahead, middle %s at (%.0f, %.0f)"), To.Size2D(), It->GetBodyHeight() * 120.f, Ahead, bMid ? TEXT("on screen") : TEXT("off screen"), Mid.X, Mid.Y);
				return true;
			}
		}
	}
	return false;
}

bool FLGChapterBot::LensBadlyTilted(const ALGCharacter* A) const
{
	const APlayerController* PC = Cast<APlayerController>(A->GetController());
	if (!PC || !PC->PlayerCameraManager || FParse::Param(LGLaunch::Line(), TEXT("devBotNoHold"))) return false;
	const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
	if (R.Pitch < -28.f || FMath::Abs(R.Roll) > 8.f) { HoldWhy = FString::Printf(TEXT("lens pitched %.0f, rolled %.0f"), R.Pitch, R.Roll); return true; }
	return false;
}

// seconds until this foe's blow lands: as the strike book has it (LGFoeMind), else the rest of its wind-up and the usual contact
static float BlowLandsIn(const ALGEnemy* Foe)
{
	const ULGAttackTokenSubsystem* Tokens = Foe->GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const float Booked = Tokens ? static_cast<float>(Foe->LandsAt() - Tokens->GetGameTime()) : -1.f;
	return Booked > 0.f && Booked < 4.f ? Booked : FMath::Max(0.f, Foe->GetStateTimer()) + 0.08f;
}

bool FLGChapterBot::OpenEyes() const
{
	static const int32 Want = [] { int32 V = -1; FParse::Value(LGLaunch::Line(), TEXT("devBotEyes="), V); return V; }();
	if (Want >= 0) return Want > 0;
	const ALGChapterDirector* D = Mode.IsValid() && Mode->IsDirected() ? Mode->GetDirector() : nullptr;
	return D && D->GetChapter() >= LGCore::BotEyes::FromChapter;
}

// (true: his thumb has answered, or waits for the moment)
bool FLGChapterBot::SeesComing(ALGCharacter* A, ALGEnemy* Foe)
{
	namespace BE = LGCore::BotEyes;
	const bool bExpert = Profile == LGCore::BotSkill::EProfile::Expert;
	FoughtFoe = Foe;
	if (A->IsDodging() || Skill.bIdle) return false;
	const FVector P = A->GetActorLocation();
	for (TActorIterator<ALGFireOrb> It(A->GetWorld()); It; ++It)
	{
		FVector At;
		float InS = 0.f, ForS = 0.f;
		if (!It->Ring(At, InS, ForS) || InS <= 0.f || FVector::Dist2D(P, At) > (LGCore::FoeBrain::LobBlastM + BE::RingMoreM) * 100.f) continue;
		if (RingOf.Get() != *It) { RingOf = *It; bRingDone = false; RingAnswer = BE::RingAnswerS(Skill, FMath::FRand(), FMath::FRand()); }
		if (bRingDone || RingAnswer < 0.f || ForS < RingAnswer) continue;
		bRingDone = true; ++BeatRolls; ++Rolls;
		FVector Out = (P - At).GetSafeNormal2D();
		if (Out.IsNearlyZero()) Out = Foe ? FVector::CrossProduct(FVector::UpVector, (Foe->GetActorLocation() - P).GetSafeNormal2D()) : A->GetActorRightVector();
		A->BotMove(FVector2D(Out.X, Out.Y).GetSafeNormal());
		Tap(A, TEXT("IA_Roll"));
		Cool = 0.55f;
		return true;
	}
	const ALGChapterDirector* D = Mode.IsValid() ? Mode->GetDirector() : nullptr;
	if (!D) return false;
	TArray<ALGEnemy*, TInlineAllocator<12>> Who;
	TArray<BE::FComing, TInlineAllocator<12>> Coming;
	const APlayerController* PC = Cast<APlayerController>(A->GetController());
	for (const TWeakObjectPtr<ALGEnemy>& E : D->Alive())
	{
		ALGEnemy* O = E.Get();
		if (!O || O->IsDead() || O->IsHidden() || O->GetFoeState() != ELGFoeState::Windup || O->IsRangedPressing()) continue;
		BE::FComing C;
		C.LandsS = BlowLandsIn(O);
		C.bFought = O == Foe;
		const float Far = FVector::Dist2D(P, O->GetActorLocation()) / 100.f;
		C.bReaches = Far <= (O->IsSweeping() ? 4.6f : FMath::Max(3.5f, LGCore::FoeBrain::AttackFrom(O->BrainKind(), O->PresentBlow()) + 0.3f));
		if (PC && PC->PlayerCameraManager)
			C.bSeen = FMath::Abs(FMath::FindDeltaAngleDegrees(PC->PlayerCameraManager->GetCameraRotation().Yaw, (O->GetActorLocation() - PC->PlayerCameraManager->GetCameraLocation()).Rotation().Yaw)) < PC->PlayerCameraManager->GetFOVAngle() * 0.5f;
		Who.Add(O);
		Coming.Add(C);
	}
	const int32 I = BE::First(Coming.GetData(), Coming.Num(), bExpert);
	return I >= 0 && Defend(A, Who[I], FVector::Dist2D(P, Who[I]->GetActorLocation()) / 100.f);
}

// one decision per wind-up: roll (RollP), else parry (ParryP of the rest); a Wickeye's draw: PULL its lens
// (counters: the expert always, the casual on half the draws), else roll off the line once it turns solid
bool FLGChapterBot::Defend(ALGCharacter* A, ALGEnemy* Foe, float Dist)
{
	// r2: a boss grab (a blue glow 0.9 s, a 0.35 s lunge, then the catch) is rolled on RollP of them, the roll's immunity
	// over the catch; the average thumb a little early or late (avg-after-7: it never answered one, 21 caught, a third of
	// its damage)
	if (const float CatchIn = Foe->GrabCatchIn(); CatchIn >= 0.f)
	{
		if (GrabFoe.Get() != Foe || !bGrabSeen)
		{
			GrabFoe = Foe;
			bGrabSeen = true;
			bGrabRoll = FMath::FRand() < Skill.RollP;
			GrabRollAt = Skill.ReactS > 0.f ? FMath::FRandRange(0.1f, 0.45f) : 0.25f;
		}
		if (bGrabRoll && CatchIn <= GrabRollAt)
		{
			bGrabRoll = false; ++BeatRolls; ++Rolls;
			if (Skill.bRollAway) MoveToward(A, A->GetActorLocation() + (A->GetActorLocation() - Foe->GetActorLocation()).GetSafeNormal2D() * 500.f);
			Tap(A, TEXT("IA_Roll"));
			Cool = 0.55f;
			return true;
		}
		return false;
	}
	bGrabSeen = false;
	if (Foe->GetFoeState() != ELGFoeState::Windup) { DefFoe.Reset(); return false; }
	const bool bEyes = OpenEyes();
	if (DefFoe.Get() != Foe || Foe->GetAttackTime() < DefAttackTime)
	{
		DefFoe = Foe;
		bDefDone = false;
		const float R = FMath::FRand();
		DefChoice = Foe->IsLensOpen() && Skill.bCounters && (Profile != LGCore::BotSkill::EProfile::Casual || FMath::FRand() < 0.5f) ? 3
			: R < Skill.RollP * (bEyes && FoughtFoe.IsValid() && Foe != FoughtFoe.Get() && Profile != LGCore::BotSkill::EProfile::Expert ? LGCore::BotEyes::OthersP : 1.f) ? 1 : FMath::FRand() < Skill.ParryP ? 2 : 0;
		// r2 (the average thumb): it answers ReactS-ReactS+ReactJitterS in, blocks only an amber (parryable) blow, and
		// blocks within a third of a second of it landing (the parry takes the last fifth)
		DefReact = Skill.ReactS + FMath::FRand() * Skill.ReactJitterS;
		DefParryAt = Skill.ReactS > 0.f ? FMath::FRandRange(0.f, 0.35f) : 0.1f;
		if (Skill.ReactS > 0.f && DefChoice == 2 && Foe->GetKind() == ELGFoeKind::Mardun && Foe->GetKindAttack() != FName(TEXT("sweep"))) DefChoice = 0;
	}
	DefAttackTime = Foe->GetAttackTime();
	if (bDefDone || DefChoice == 0) return false;
	if (Skill.ReactS > 0.f && Foe->GetAttackTime() < DefReact) return false;
	const float Left = Foe->GetStateTimer();
	if (DefChoice == 3)
	{
		if (!Foe->IsLensOpen() || Foe->GetAttackTime() < 0.25f) return false; // (a player's reaction: a quarter second in)
		bDefDone = true; ++BeatCounters; ++Counters;
		Face(A, Foe->GetActorLocation());
		Tap(A, TEXT("IA_Pull"));
		Cool = 0.9f;
		return true;
	}
	if (Foe->IsDrawingBow())
	{
		// the bolt: roll sideways off the line once it is solid (the draw's timer ends 0.5 s after the release)
		if (DefChoice == 1 && Left <= 0.95f && Left > 0.5f)
		{
			bDefDone = true; ++BeatRolls; ++Rolls;
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (Foe->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D());
			A->BotMove(FVector2D(Side.X, Side.Y).GetSafeNormal());
			Tap(A, TEXT("IA_Roll"));
			Cool = 0.55f;
			return true;
		}
		return false;
	}
	// the red sweep reaches 4 m (a roll goes through it); the expert waits out the feint's false flare
	// (r2: the Drowned King's blows each reach their own distance)
	const float DefReach = Foe->GetKind() == ELGFoeKind::Mardun && !Foe->GetKindAttack().IsNone() ? LGCore::MardunFight::ReachFor(LG::RuleWord(Foe->GetKindAttack())) + 0.3f : 0.f;
	if (Dist > (DefReach > 0.f ? DefReach : Foe->IsSweeping() ? 4.6f : bEyes ? FMath::Max(3.5f, LGCore::FoeBrain::AttackFrom(Foe->BrainKind(), Foe->PresentBlow()) + 0.3f) : 3.5f)) return false;
	// (the expert rolls through Veyr's blows inside the roll's 0.46 s of immunity, the last 0.3 s of a wind-up: a roll at
	// the first glow is spent before the axe lands, which is what his feint and his 4 m sweep punish)
	if (DefChoice == 1 && Foe->GetKind() == ELGFoeKind::Veyr && Profile == LGCore::BotSkill::EProfile::Expert && Left > 0.3f) return true;
	// (part 12 on he does so before every blow; until shortly before he strikes on)
	if (bEyes && DefChoice == 1 && Profile == LGCore::BotSkill::EProfile::Expert && Foe->GetKind() != ELGFoeKind::Veyr)
		switch (LGCore::BotEyes::Timed(BlowLandsIn(Foe)))
		{
		case LGCore::BotEyes::ERoll::NotYet: return false;
		case LGCore::BotEyes::ERoll::Still: return true;
		default: break;
		}
	if (DefChoice == 1)
	{
		bDefDone = true; ++BeatRolls; ++Rolls;
		// (the average thumb rolls away from him, the stick pulled back; the others roll where Arin faces)
		if (Skill.bRollAway) MoveToward(A, A->GetActorLocation() + (A->GetActorLocation() - Foe->GetActorLocation()).GetSafeNormal2D() * 500.f);
		Tap(A, TEXT("IA_Roll"));
		Cool = 0.55f;
		return true;
	}
	if (DefChoice == 2 && Left <= DefParryAt)
	{
		bDefDone = true; ++BeatParryTries; ++ParryTries;
		A->BotPress(FName(TEXT("IA_Guard")));
		GuardLeft = 0.4f;
		Cool = 0.45f;
		return true;
	}
	return false;
}

void FLGChapterBot::TickTtk()
{
	for (auto It = Engaged.CreateIterator(); It; ++It)
	{
		const ALGEnemy* E = It->Key.Get();
		if (E && !E->IsDead()) continue;
		if (E)
		{
			TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), E->GetDisplayName().ToString());
			O->SetNumberField(TEXT("s"), FMath::RoundToInt((Time - It->Value) * 10.f) / 10.0);
			if (E->IsWickeye()) O->SetBoolField(TEXT("eye_broken"), E->IsEyeBroken());
			if (E->HasPoise() || E->GetClanks() > 0) O->SetNumberField(TEXT("clanks"), E->GetClanks());
			BeatTtk.Add(MakeShared<FJsonValueObject>(O));
		}
		It.RemoveCurrent();
	}
}

#if !UE_BUILD_SHIPPING
// a probe of LGCore/LGBotFall.h in the world: from Up over the ground he walks from, down
// on the channel he stands on (bodies passed through, as the fall judge passes them, LGCore::Fall::SolidPastBodies). A
// start inside a rock's hull is no way on, a slope under normal 0.7 no ground (the fall tour's), nor is ground with no room
// for his body (LGSolid::Blocked), nor a cell outside the play area.
// the room is asked BodyUpCm over the ground, where the sweep between two cells goes.
// b27 asked it 3 cm over the ground: his capsule (36 cm round with the skin off) set that low over a slope stands in
// the slope from 29 degrees up, and the path down to the glasswater is 30 (JS z -288 to -300), so the search read the
// gorge's mouth as closed from wall to wall and never left the ice (4519 cells, "no fall to show")
static LGCore::BotFall::FProbe ForcedFallProbe(const ALGCharacter* A, const ALGPlayBounds* B, const FVector2D& At, float FromZ, float Up)
{
	namespace BF = LGCore::BotFall;
	UWorld* W = A->GetWorld();
	if (B && B->HasArea() && B->OutsideBy(FVector(At.X, At.Y, FromZ)) > 0.f) return { BF::EKind::Outside, 0.f };
	const FVector Start(At.X, At.Y, FromZ + Up), End(At.X, At.Y, FromZ - BF::DownCm);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBotFallProbe), false, A);
	TArray<FOverlapResult> Ov;
	if (W->OverlapMultiByChannel(Ov, Start, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(15.f), Q))
		for (const FOverlapResult& O : Ov)
		{
			const UPrimitiveComponent* C = O.GetComponent();
			if (O.bBlockingHit && C && !(C->GetOwner() && C->GetOwner()->IsA<APawn>())) return { BF::EKind::Blocked, static_cast<float>(Start.Z) };
		}
	FHitResult H;
	const bool bGround = LGCore::Fall::SolidPastBodies([&](int)
	{
		FHitResult Hit;
		if (!W->LineTraceSingleByChannel(Hit, Start, End, ECC_Pawn, Q)) return LGCore::Fall::EMet::Nothing;
		if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>()) { Q.AddIgnoredActor(Hit.GetActor()); return LGCore::Fall::EMet::Body; }
		H = Hit;
		return LGCore::Fall::EMet::Solid;
	});
	if (!bGround) return { BF::EKind::Void, 0.f };
	const float Z = static_cast<float>(H.ImpactPoint.Z);
	if (H.ImpactNormal.Z < 0.7f) return { BF::EKind::Steep, Z };
	const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	if (LGSolid::Blocked(A, FVector(At.X, At.Y, Z + Half + BF::BodyUpCm))) return { BF::EKind::Blocked, Z };
	return { BF::EKind::Ground, Z };
}

// his body from the one ground to the other, BodyUpCm over the higher of the two: a wall of the mountain's own ground is seen
// here and not by a probe that starts inside it (nothing under its sheet reads as a chasm)
static bool ForcedFallClear(const ALGCharacter* A, const FVector2D& From, float FromZ, const FVector2D& To, float ToZ)
{
	const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	const double Z = FMath::Max(FromZ, ToZ) + Half + LGCore::BotFall::BodyUpCm;
	return LGSolid::PathClear(A, FVector(From.X, From.Y, Z), FVector(To.X, To.Y, Z));
}

void FLGChapterBot::BeginFallSearch(ALGCharacter* A, LGCore::BotFall::ELook Look)
{
	namespace BF = LGCore::BotFall;
	const FVector L = A->GetActorLocation();
	const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	const int32 OX = FMath::RoundToInt32(L.X / BF::CellCm), OY = FMath::RoundToInt32(L.Y / BF::CellCm);
	FallQA.Origin = FVector(OX * BF::CellCm, OY * BF::CellCm, L.Z - Half);
	FallJumpEnd(A);
	if (!FallQA.Search) FallQA.Search = MakeUnique<BF::FSearch>();
	FallQA.Search->Start(static_cast<float>(FallQA.Origin.Z), OX, OY, Look);
	FallQA.Phase = BF::EPhase::Scan;
}

// the jump key let go (held into the fall it would be a glide, and a glide's height is no fall: ALGCharacter::TickAir)
void FLGChapterBot::FallJumpEnd(ALGCharacter* A)
{
	if (FallQA.Jump.bHeld) A->BotRelease(FName(TEXT("IA_Jump")));
	FallQA.Jump = LGCore::BotFall::FJump();
	FallQA.BlockedS = 0.f;
}

void FLGChapterBot::FallWalk(ALGCharacter* A, int32 Ix, float Dt)
{
	namespace BF = LGCore::BotFall;
	const FVector Here = A->GetActorLocation(), Next = FallQA.Way[Ix];
	const UCharacterMovementComponent* Mv = A->GetCharacterMovement();
	const bool bOnGround = Mv && Mv->IsMovingOnGround();
	const float Speed = static_cast<float>(A->GetVelocity().Size2D()), Near = static_cast<float>(FVector::Dist2D(Here, Next)), Rise = static_cast<float>(Next.Z - Here.Z);
	if (Ix != FallQA.JumpIx) { FallQA.JumpIx = Ix; FallQA.JumpsHere = 0; }
	FallQA.BlockedS = bOnGround && Speed < BF::JumpSlowCms && A->IsFreeToAttack() && !A->GetCombo()->IsAttacking() ? FallQA.BlockedS + Dt : 0.f;
	if (!FallQA.Jump.Active() && bOnGround && FallQA.JumpsHere < BF::JumpTries && BF::WantsJump(Rise, Near, Speed, FallQA.BlockedS))
	{
		FallQA.Jump.Begin();
		FallQA.BlockedS = 0.f;
		StuckFor = 0.f; // (the stuck hop, a teleport, only after JumpTries jumps at one place)
		++FallQA.JumpsHere;
		++FallQA.Jumps;
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: jumps up the way at (%.0f, %.0f, %.0f), the next cell %.1f m over him"), Here.X, Here.Y, Here.Z, Rise / 100.f);
	}
	switch (FallQA.Jump.Step(Dt, static_cast<float>(A->GetVelocity().Z), bOnGround))
	{
	case BF::EKey::Press: A->BotPress(FName(TEXT("IA_Jump"))); break;
	case BF::EKey::Release: A->BotRelease(FName(TEXT("IA_Jump"))); break;
	default: break;
	}
	Steer(A, Next, 0.f, Dt);
}

bool FLGChapterBot::ForcedFall(ALGCharacter* A, ALGEnemy* Foe, float Dt)
{
	namespace BF = LGCore::BotFall;
	using P = BF::EPhase;
	if (FallQA.AtS < 0.f || !Foe) return false;
	const FVector Here = A->GetActorLocation();
	const UCharacterMovementComponent* Mv = A->GetCharacterMovement();
	const float Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	auto Dist2 = [](const FVector& L, const FVector& R) { return static_cast<float>(FVector::Dist2D(L, R)); };
	auto NearestWay = [&](const FVector& At)
	{
		std::vector<float> Xs, Ys;
		for (const FVector& V : FallQA.Way) { Xs.push_back(static_cast<float>(V.X)); Ys.push_back(static_cast<float>(V.Y)); }
		return static_cast<int32>(BF::NearestOnWay(Xs, Ys, static_cast<float>(At.X), static_cast<float>(At.Y), BF::OffPathCm));
	};
	// his death, by the fall judge (a landing 13 m or more down, a pit, the void): the stick let go until he is back. One
	// after the walk back is walked back from the same way
	if (A->IsFallDying())
	{
		if (FallQA.Phase != P::Dying)
		{
			if (FallQA.Phase == P::Over)
			{
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: over the edge at (%.0f, %.0f, %.0f), his death by %s, %.1f s into the fight with %s"), Here.X, Here.Y, Here.Z, *A->FallWhy, Time - Engaged.FindRef(Foe), *Foe->GetName());
			}
			else
			{
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: another fall, his death by %s at (%.0f, %.0f, %.0f) (%s)"), *A->FallWhy, Here.X, Here.Y, Here.Z, UTF8_TO_TCHAR(BF::Name(FallQA.Phase)));
			}
			if (RetryFrom < 0.f) { RetryBeat = LastBeat; RetryFrom = Time; }
			FallJumpEnd(A);
			FallQA.Phase = P::Dying;
		}
		A->BotMove(FVector2D::ZeroVector);
		return true;
	}
	switch (FallQA.Phase)
	{
	case P::Armed:
		if (!Foe->IsBoss() || Foe->IsHidden() || !BF::Due(Time - Engaged.FindRef(Foe), FallQA.AtS)) return false;
		BeginFallSearch(A);
		Assists.Add(FString::Printf(TEXT("forced fall: walked off the nearest deadly drop %.0f s into the fight (-devBotFallAt)"), FallQA.AtS));
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: %.1f s into the fight with %s, looking for the nearest deadly drop from (%.0f, %.0f, %.0f)"), Time - Engaged.FindRef(Foe), *Foe->GetName(), Here.X, Here.Y, Here.Z);
		return false; // (it kites on while it looks)
	case P::Scan:
	{
		const ALGPlayBounds* B = ALGPlayBounds::Get(A->GetWorld());
		const FVector O = FallQA.Origin;
		auto At = [&](int X, int Y) { return FVector2D(O.X + X * BF::CellCm, O.Y + Y * BF::CellCm); };
		const BF::FSearch::EState State = FallQA.Search->Run(
			[&](int X, int Y, float FromZ) { return ForcedFallProbe(A, B, At(X, Y), FromZ, FallQA.Search->ProbeUp()); },
			[&](int X0, int Y0, float Z0, int X1, int Y1, float Z1) { return ForcedFallClear(A, At(X0, Y0), Z0, At(X1, Y1), Z1); },
			BF::ProbesPerTick);
		if (State == BF::FSearch::EState::Searching) return false;
		// (how far it came: the cell furthest from where it began, for a run that finds nothing to say where it stopped)
		auto Furthest = [&]()
		{
			int BX = 0, BY = 0;
			for (int X = -BF::RadiusCells; X <= BF::RadiusCells; ++X)
				for (int Y = -BF::RadiusCells; Y <= BF::RadiusCells; ++Y)
					if (X * X + Y * Y > BX * BX + BY * BY && FallQA.Search->Reached(X, Y)) { BX = X; BY = Y; }
			const FVector2D XY = At(BX, BY);
			return FString::Printf(TEXT("the furthest cell it came to (%.0f, %.0f, %.0f), %.0f m off"), XY.X, XY.Y, FallQA.Search->GroundOf(BX, BY), FMath::Sqrt(static_cast<float>(BX * BX + BY * BY)) * BF::CellCm / 100.f);
		};
		if (State != BF::FSearch::EState::Found && FallQA.Search->GetLook() == BF::ELook::Sure)
		{
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: no deadly drop by steps he jumps for sure (%d cells, %d probes; %s): looking again with steps to %.1f m"), FallQA.Search->GetPops(), FallQA.Search->GetProbes(), *Furthest(), BF::StepUpHighCm / 100.f);
			BeginFallSearch(A, BF::ELook::High);
			return false;
		}
		if (State != BF::FSearch::EState::Found && FallQA.Search->GetLook() == BF::ELook::High)
		{
			// (ended here, "no fall to show". Now the same steps by the ground alone, through cells that
			// read as no room for his body and with no sweep between two: an edge for him to be set down at)
			UE_LOG(LogLastGod, Warning, TEXT("ChapterBot: forced fall: no deadly drop within %.0f m of (%.0f, %.0f, %.0f) by the walk (%d cells, %d probes; %s): looking by the ground alone, for a set-down"), BF::RadiusCells * BF::CellCm / 100.f, O.X, O.Y, O.Z, FallQA.Search->GetPops(), FallQA.Search->GetProbes(), *Furthest());
			BeginFallSearch(A, BF::ELook::Set);
			return false;
		}
		if (State != BF::FSearch::EState::Found)
		{
			UE_LOG(LogLastGod, Warning, TEXT("ChapterBot: forced fall: no deadly drop within %.0f m of (%.0f, %.0f, %.0f) by the ground alone either (%d cells, %d probes; %s): no fall to show"), BF::RadiusCells * BF::CellCm / 100.f, O.X, O.Y, O.Z, FallQA.Search->GetPops(), FallQA.Search->GetProbes(), *Furthest());
			FallQA.Phase = P::Done;
			return false;
		}
		const BF::FEdge& E = FallQA.Search->Found();
		FallQA.bSetDown = FallQA.Search->IsSet();
		FallQA.Way.Reset();
		for (const std::pair<int, int>& C : FallQA.Search->Walk())
		{
			const FVector2D XY = At(C.first, C.second);
			FallQA.Way.Add(FVector(XY.X, XY.Y, FallQA.Search->WalkZ(C.first, C.second) + Half));
		}
		FallQA.DirYaw = FVector(static_cast<float>(BF::DX[E.Dir]), static_cast<float>(BF::DY[E.Dir]), 0.f).Rotation().Yaw;
		FallQA.WayIx = 0;
		FallQA.WalkS = 0.f;
		FallQA.Phase = P::Walk;
		const FVector2D Edge = At(E.X, E.Y);
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: the nearest deadly drop is at (%.0f, %.0f, %.0f), %s down, %.0f m of walking from (%.0f, %.0f, %.0f) (%d cells looked at, %d probes, %d body sweeps): %s"),
			Edge.X, Edge.Y, E.ZCm, E.DropCm < 0.f ? TEXT("no ground 30 m") : *FString::Printf(TEXT("%.1f m"), E.DropCm / 100.f), E.Cost * BF::CellCm / 1000.f, Here.X, Here.Y, Here.Z, FallQA.Search->GetPops(), FallQA.Search->GetProbes() - FallQA.Search->GetSweeps(), FallQA.Search->GetSweeps(),
			FallQA.bSetDown ? TEXT("no walk to it was found, he is set down on its approach") : TEXT("walking to it"));
		return false;
	}
	case P::Walk:
	{
		FallQA.WalkS += Dt;
		while (FallQA.WayIx < FallQA.Way.Num() && Dist2(Here, FallQA.Way[FallQA.WayIx]) <= BF::WaypointCm) ++FallQA.WayIx;
		if (!FallQA.bSetDown && FallQA.WayIx < FallQA.Way.Num() && Dist2(Here, FallQA.Way[FallQA.WayIx]) > BF::OffPathCm)
		{
			// (knocked off the way: on from the nearest cell of it, or the way looked for again from here)
			const int32 Ix = NearestWay(Here);
			if (Ix >= 0) FallQA.WayIx = Ix;
			// (not before the way's first cell. He kites on for the second or two the looks take and can
			// stand 7 m from where they began; he walks there over the ice. Looking again from each new spot would have
			// spent the six replans at the start, another look's kiting apart each time)
			else if (FallQA.WayIx > 0 && FallQA.Replans < BF::Replans)
			{
				++FallQA.Replans;
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: %.1f m off the way at (%.0f, %.0f, %.0f): looking for it again (%d)"), Dist2(Here, FallQA.Way[FallQA.WayIx]) / 100.f, Here.X, Here.Y, Here.Z, FallQA.Replans);
				BeginFallSearch(A);
				return false;
			}
		}
		const bool bLate = FallQA.bSetDown || FallQA.WalkS > BF::WalkLimitS;
		if (bLate && FallQA.Way.Num() >= 2)
		{
			// (the fall tour's way to an edge: set down on the approach, then on his own feet off it)
			const FVector Approach = FallQA.Way[FallQA.Way.Num() - 2];
			const FRotator Face(0.f, FallQA.DirYaw, 0.f);
			// (BodyUpCm over that ground, where the look found room for his body; 3 cm over it is in the
			// ground on a slope, b27's own fault, and LGSolid::Place would look for another spot or refuse)
			LGSolid::Place(A, Approach + FVector(0.f, 0.f, BF::BodyUpCm), &Face, 60.f);
			++Teleports;
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: %s: set down on the approach at (%.0f, %.0f, %.0f) (a teleport)"), FallQA.bSetDown ? TEXT("no walk to the edge") : *FString::Printf(TEXT("still on the way after %.0f s"), FallQA.WalkS), A->GetActorLocation().X, A->GetActorLocation().Y, A->GetActorLocation().Z);
			FallQA.bSetDown = false;
		}
		if (bLate || FallQA.WayIx >= FallQA.Way.Num())
		{
			FallQA.Phase = P::Over;
			FallQA.OverS = FallQA.GroundS = 0.f;
			FallQA.bLeftGround = false;
			FallJumpEnd(A);
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: at the edge after %.1f s of walking (%d jumps), walking on off it"), FallQA.WalkS, FallQA.Jumps);
			return true;
		}
		FallWalk(A, FallQA.WayIx, Dt);
		return true;
	}
	case P::Over:
	{
		FallQA.OverS += Dt;
		if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && CamHold <= 0.f) PC->SetControlRotation(FRotator(-12.f, FallQA.DirYaw, 0.f));
		// (the stick worked out against the yaw the view has, as the kite's own steps are (MoveToward).
		// "Forward" was the view's forward: in a boss fight the view is the fight's, and with it turned to the Drowned
		// King behind him he would have walked back from the edge. Toward a point 10 m out over the drop)
		MoveToward(A, FallQA.Way.Last() + FRotator(0.f, FallQA.DirYaw, 0.f).Vector() * 1000.f);
		const bool bOnGround = Mv && Mv->IsMovingOnGround();
		if (!bOnGround)
		{
			FallQA.GroundS = 0.f;
			if (!FallQA.bLeftGround && Here.Z < FallQA.Way.Last().Z - 100.f)
			{
				FallQA.bLeftGround = true;
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: off the ground at (%.0f, %.0f, %.0f)"), Here.X, Here.Y, Here.Z);
			}
		}
		else if (FallQA.bLeftGround) FallQA.GroundS += Dt;
		const bool bAlive = BF::LandedAlive(FallQA.bLeftGround, bOnGround, A->IsFallDying(), FallQA.GroundS);
		if (bAlive || BF::EdgeRefused(FallQA.bLeftGround, FallQA.OverS))
		{
			const BF::FEdge& E = FallQA.Search->Found();
			FallQA.Search->Exclude(E.X, E.Y, E.Dir);
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: %s at (%.0f, %.0f, %.0f): that edge is no good (%d of %d)"), bAlive ? TEXT("he landed alive") : TEXT("never off the ground"), Here.X, Here.Y, Here.Z, FallQA.Tries + 1, BF::Tries);
			if (++FallQA.Tries >= BF::Tries)
			{
				UE_LOG(LogLastGod, Warning, TEXT("ChapterBot: forced fall: given up after %d edges"), FallQA.Tries);
				FallQA.Phase = P::Done;
				return false;
			}
			BeginFallSearch(A);
			return false;
		}
		return true;
	}
	case P::Dying:
	{
		// he is back: by the gap (on the rim, the fight 150 m off), or at the checkpoint's own spot in the arena
		const int32 Ix = FallQA.Way.Num() ? NearestWay(Here) : -1;
		if (Ix < 0 || Dist2(Here, FallQA.Way[0]) <= BF::BackNearCm)
		{
			Engaged.FindOrAdd(Foe) = Time;
			FallQA.Phase = P::Done;
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: on his feet again at (%.0f, %.0f, %.0f), %.0f m from %s: the fight goes on"), Here.X, Here.Y, Here.Z, FVector::Dist2D(Here, Foe->GetActorLocation()) / 100.f, *Foe->GetName());
			return false;
		}
		FallQA.BackIx = Ix;
		FallQA.BackS = 0.f;
		FallQA.Phase = P::Back;
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: on his feet again at (%.0f, %.0f, %.0f), by the way %.0f m from where the walk began: walking back"), Here.X, Here.Y, Here.Z, Ix * BF::CellCm / 100.f);
		return true;
	}
	case P::Back:
	{
		FallQA.BackS += Dt;
		while (FallQA.BackIx >= 0 && Dist2(Here, FallQA.Way[FallQA.BackIx]) <= BF::WaypointCm) --FallQA.BackIx;
		if (FallQA.BackIx < 0 || Dist2(Here, FallQA.Way[0]) <= BF::BackNearCm || FallQA.BackS > BF::BackLimitS)
		{
			Engaged.FindOrAdd(Foe) = Time;
			FallJumpEnd(A);
			FallQA.Phase = P::Done;
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced fall: back where the walk began%s after %.1f s, %.0f m from %s: the kite's clock starts over"), FallQA.BackS > BF::BackLimitS ? TEXT(" (given up)") : TEXT(""), FallQA.BackS, FVector::Dist2D(Here, Foe->GetActorLocation()) / 100.f, *Foe->GetName());
			return false;
		}
		if (Dist2(Here, FallQA.Way[FallQA.BackIx]) > BF::OffPathCm)
			if (const int32 Ix = NearestWay(Here); Ix >= 0) FallQA.BackIx = Ix;
		FallWalk(A, FallQA.BackIx, Dt);
		return true;
	}
	default: return false;
	}
}
#endif

void FLGChapterBot::Fight(ALGCharacter* A, ALGEnemy* Foe, float Dt)
{
	if (!Engaged.Contains(Foe)) Engaged.Add(Foe, Time);
#if !UE_BUILD_SHIPPING
	// -devBotFallAt=<s>, off the nearest deadly drop that far into a boss fight, and back
	if (ForcedFall(A, Foe, Dt)) return;
#endif
	const float Dist = FVector::Dist2D(A->GetActorLocation(), Foe->GetActorLocation()) / 100.f;
	// QA (-devBotSkill=idle): a player who walks up to a foe and stands there must be attacked within a few seconds
	// (a report from a 1.0.26 recording: Veyr stood a minute beside an idle hero and never struck). Logged as "IdleBot:"
	if (Skill.bIdle)
	{
		if (IdleFoe != Foe) { IdleFoe = Foe; IdleSince = -1.f; bIdleHit = false; }
		if (IdleSince < 0.f && Dist > 2.5f) { Steer(A, Foe->GetActorLocation(), 220.f, Dt); return; }
		A->BotMove(FVector2D::ZeroVector);
		const float Hp = A->GetHealth() ? A->GetHealth()->GetHealth() : 0.f;
		if (IdleSince < 0.f) { IdleSince = Time; IdleHp = Hp; UE_LOG(LogLastGod, Log, TEXT("IdleBot: standing still %.1f m from %s (hp %.0f)"), Dist, *Foe->GetName(), Hp); }
		if (!bIdleHit && Hp < IdleHp) { bIdleHit = true; UE_LOG(LogLastGod, Log, TEXT("IdleBot: %s first hit the standing hero after %.1f s (hp %.0f -> %.0f)"), *Foe->GetName(), Time - IdleSince, IdleHp, Hp); }
		if (!bIdleHit && Time - IdleSince > 20.f && Time - IdleSince - Dt <= 20.f) UE_LOG(LogLastGod, Warning, TEXT("IdleBot: %s did not hit the standing hero in 20 s (%.1f m, state %d)"), *Foe->GetName(), Dist, static_cast<int32>(Foe->GetFoeState()));
		return;
	}
	// r2 QA (-devBotSkill=kite): a player who runs from a boss, 9-12 m off, round and round, never striking:
	// the boss must close on him and hurt him (Tools/mardun_gate.py --kite). Ends the run KiteSeconds into the fight with
	// the Drowned King's summary
	if (Skill.bKite && Foe->IsBoss())
	{
		const FVector Away = (A->GetActorLocation() - Foe->GetActorLocation()).GetSafeNormal2D();
		const FVector Side(-Away.Y * KiteSign, Away.X * KiteSign, 0.f);
		if ((KiteTurn -= Dt) <= 0.f) { KiteTurn = FMath::FRandRange(4.f, 8.f); KiteSign = FMath::RandBool() ? 1.f : -1.f; }
		const FVector Want = Dist < Skill.KiteNearM ? Away + Side * 0.6f : Dist > Skill.KiteFarM ? -Away * 0.6f + Side : Side + Away * 0.15f;
		MoveToward(A, A->GetActorLocation() + Want.GetSafeNormal() * 500.f);
		const bool bKiteWaits =
#if !UE_BUILD_SHIPPING
			// (not while -devBotFallAt looks for its drop: the run's point is the fall and the retry)
			LGCore::BotFall::HoldsKiteEnd(FallQA.Phase);
#else
			false;
#endif
		if (!bKiteWaits && !bKiteDone && Foe->GetKind() == ELGFoeKind::Mardun && Time - Engaged.FindRef(Foe) > Skill.KiteSeconds)
		{
			bKiteDone = true;
			UE_LOG(LogLastGod, Log, TEXT("KiteBot: %.0f s kept %.0f-%.0f m off %s, never striking; health %.0f"), Skill.KiteSeconds, Skill.KiteNearM, Skill.KiteFarM, *Foe->GetName(), A->GetHealth()->GetHealth());
			Foe->LogMardunSummaryNow(TEXT("kite"));
			FGenericPlatformMisc::RequestExit(false);
		}
		return;
	}
	// (LGCore/LGVeyr.h): the Hollow Howl drags Arin in for 3 s, then a shockwave. Decided once per howl: the expert
	// always breaks away (and jumps the wave if still close), the default profile on 6 howls in 10, the casual on 1 in 4
	if (Foe->GetKind() == ELGFoeKind::Veyr && Foe->IsHowling())
	{
		if (HowlFoe.Get() != Foe || HowlSwing != Foe->GetSwings())
		{
			HowlFoe = Foe;
			HowlSwing = Foe->GetSwings();
			bHowlJumped = false;
			bHowlEvade = Profile == LGCore::BotSkill::EProfile::Expert || (Profile == LGCore::BotSkill::EProfile::Casual ? FMath::FRand() < 0.25f : Profile != LGCore::BotSkill::EProfile::Masher && FMath::FRand() < 0.6f);
		}
		if (bHowlEvade)
		{
			const FVector Away = (A->GetActorLocation() - Foe->GetActorLocation()).GetSafeNormal2D();
			A->BotMove(FVector2D(Away.X, Away.Y));
			if (!bHowlJumped && Foe->GetFoeState() == ELGFoeState::Windup && Foe->GetStateTimer() <= 0.25f && Dist < LGCore::VeyrFight::ShockReachM + 0.3f)
			{
				bHowlJumped = true;
				Tap(A, TEXT("IA_Jump"));
			}
			return;
		}
	}
	// (-devBotBossReach=<m> fights a boss from closer, as a player does up close; the difficulty runs use 2.2)
	static const float BossReach = [] { float V = 3.2f; FParse::Value(LGLaunch::Line(), TEXT("devBotBossReach="), V); return V; }();
	const float Reach = Foe->IsBoss() ? BossReach : 2.0f;
	// a boss: locked on, as a player fights one (the lock frames Arin and the boss together)
	// (loop 11: Tab locks the nearest foe, so with an add nearer the bot's taps unlocked and relocked every tick and
	// the lock camera never settled on the boss)
	// (loop 21: any foe it fights, as a player locks on: the lock camera slides aside and turns to the target, where
	// unlocked it sat behind Arin, "the hero's back right over the point of impact")
	if (!Foe->IsHidden() && !Foe->IsDead() && A->GetLockTarget() != Foe && !PhoneView(nullptr)) A->BotLockOn(Foe);
	if (Dist > Reach) Steer(A, Foe->GetActorLocation(), Reach * 90.f, Dt);
	else A->BotMove(FVector2D::ZeroVector);
	// (LGCore/LGThornFight.h, bot side-step): a player who reads the Thornwarden's tell rolls across it in its last
	// third of a second, whatever he was doing (the roll's immunity, 0.46 s, then covers the blow; a roll through the slam
	// or the thorns takes nothing), sideways off the line of its thorns
	if (Foe->GetKind() == ELGFoeKind::Thornwarden && Skill.bCounters && Foe->GetFoeState() == ELGFoeState::Windup && ThornStepSwing != Foe->GetSwings())
	{
		const float Left = Foe->GetStateTimer();
		const FName What = Foe->GetKindAttack();
		const float StepReach = What == FName(TEXT("thorns")) ? 14.f : What == FName(TEXT("sweep")) ? 5.8f : 5.2f;
		if (Left <= 0.34f && Left > 0.02f && Dist < StepReach && A->GetStamina() >= LGCore::ThornFight::BotStepStamina)
		{
			ThornStepSwing = Foe->GetSwings();
			++ThornSteps; ++BeatRolls; ++Rolls;
			const FVector To = (Foe->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, To) * ((ThornSteps & 1) ? 1.f : -1.f);
			// (the slam reaches all round him: out and to the side; the thorns and the sweep: across)
			const FVector Way = What == FName(TEXT("slam")) ? (Side - To).GetSafeNormal2D() : Side;
			A->BotMove(FVector2D(Way.X, Way.Y).GetSafeNormal());
			Tap(A, TEXT("IA_Roll"));
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: side-step across the Thornwarden's %s at %.1f m (%.2f s before it lands)"), *What.ToString(), Dist, Left);
			Cool = FMath::Max(Cool, 0.5f);
			return;
		}
	}
	// (its grab's blue tell came while the bot was mid-string, Cool > 0, and Defend never saw it: 6 of 8 caught.
	// A player reads the glow whatever his thumb is doing, as he does the side-step above)
	if (Foe->GetKind() == ELGFoeKind::Thornwarden && Foe->GrabCatchIn() >= 0.f)
	{
		if (Defend(A, Foe, Dist)) return;
		if (Time - ThornJumpAt > 1.f && Foe->GrabCatchIn() <= LGCore::ThornFight::BotGrabJumpS && (A->GetStamina() < 23.f || A->IsDodging()))
		{
			ThornJumpAt = Time;
			Tap(A, TEXT("IA_Jump"));
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: no roll left (stamina %.0f, rolling %d): jumps the Thornwarden's grab %.2f s before it catches"), A->GetStamina(), A->IsDodging() ? 1 : 0, Foe->GrabCatchIn());
			return;
		}
	}
	// (part 12 on: the expert reads the glow whatever his thumb is doing, the others between two taps)
	const bool bEyes = OpenEyes();
	if (bEyes && (Cool <= 0.f || Profile == LGCore::BotSkill::EProfile::Expert) && SeesComing(A, Foe)) return;
	if (Cool > 0.f) return;
	Face(A, Foe->GetActorLocation());
	// a foe winding up: roll, parry or (a Wickeye's lens) PULL, by the profile (round 35's knob: -devBotRoll=<0..1>)
	if (!bEyes && Defend(A, Foe, Dist)) return;
	// (shooting: the hook waits for the frame of the lit link, or every Mardun frame shows him frozen)
	// (r2 QA, -devBotNoHook: a player who never hooks: no PULL, and no HEAVY, whose strings Brand Lance (H L) and Searing Drag
	// (H H L) hook as they haul; masher-after-4 hooked Mardun 3 times that way)
	static const bool bNoHook = FParse::Param(LGLaunch::Line(), TEXT("devBotNoHook"));
	// (the average thumb pulls on HookP of the windows, a beat after the glow: BotSkill::HookP)
	if (Foe->IsExposed() && !bWasExposed)
	{
		bHookThis = FMath::FRand() < Skill.HookP;
		HookFrom = Time + Skill.HookReactS + FMath::FRand() * Skill.HookJitterS;
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: %s's weak point lit: %s"), *Foe->GetName(), bNoHook ? TEXT("never hooks (-devBotNoHook)") : bHookThis ? *FString::Printf(TEXT("PULL in %.1f s"), HookFrom - Time) : TEXT("missed this one"));
	}
	bWasExposed = Foe->IsExposed();
	if (!bNoHook && bHookThis && Time >= HookFrom && (Foe->GetKind() == ELGFoeKind::Veyr || Foe->GetKind() == ELGFoeKind::Mardun) && Foe->IsExposed() && Skill.bCounters && !(bShots && (!bExposedShot || !PendingShot.IsEmpty()))) { Tap(A, TEXT("IA_Pull")); Cool = 0.9f; return; }
	if (Foe->GetKind() == ELGFoeKind::Thornwarden && Skill.bCounters)
	{
		using TF = LGCore::ThornFight;
		if (Foe->IsExposed() && !bThornTailWas) { ++ThornTailsSeen; ThornTailAt = Time; ThornMashTaps = 0; }
		bThornTailWas = Foe->IsExposed();
		// -devBotTailMash: a thumb on ATTACK at the staggered body, as a player does; the game must not freeze
		if (Foe->IsExposed() && TF::BotMashNow(TailMashWindows, ThornTailsSeen, Time - ThornTailAt))
		{
			if (ThornMashTaps == 0 && Dist <= Reach) UE_LOG(LogLastGod, Log, TEXT("ChapterBot: mashes ATTACK on the Thornwarden's bared tail (window %d%s)"), ThornTailsSeen, ThornTailsSeen <= TailMashWindows ? TEXT(", the whole of it, no pull") : TEXT(""));
			Face(A, Foe->GetActorLocation());
			if (Dist > Reach) return;
			Tap(A, TEXT("IA_Light"));
			++ThornMashTaps;
			Cool = Skill.TapEvery;
			return;
		}
		if (Foe->IsExposed())
		{
			// the tail shows (it stands staggered): round its side on a ring outside its body, then PULL (the straight
			// walk to a point behind it went through its capsule, "stuck in thornwarden")
			const FVector F = Foe->GetActorLocation(), P = A->GetActorLocation();
			const FVector ToArin = (P - F).GetSafeNormal2D();
			const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(Foe->GetActorForwardVector().GetSafeNormal2D(), ToArin)), -1.f, 1.f)));
			if (!TF::CanTakeTail(true, Off - 10.f, Dist + 0.5f))
			{
				const float Yaw = TF::SideYaw(Foe->GetActorRotation().Yaw, F.X, F.Y, P.X, P.Y);
				const float Radius = Foe->GetCapsuleComponent()->GetScaledCapsuleRadius() + 180.f;
				float X = 0.f, Y = 0.f;
				TF::OrbitStep(F.X, F.Y, P.X, P.Y, Yaw, Radius, 35.f, X, Y);
				MoveToward(A, FVector(X, Y, P.Z));
				StuckFor = 0.f;
				return;
			}
			A->BotMove(FVector2D::ZeroVector);
			Face(A, F);
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: PULL on the Thornwarden's tail from %.0f deg at %.1f m"), Off, Dist);
			Tap(A, TEXT("IA_Pull"));
			Cool = 0.9f;
			return;
		}
		// FIRE whenever it is ready and it is not raging: two burns always fall inside its window
		if (Dist < 9.f && TF::BotBurnNow(A->FireReady(), false, Foe->IsRaging())) { Tap(A, TEXT("IA_Surge")); Cool = 0.8f; ++Step; return; }
	}
	if (Foe->GetKind() == ELGFoeKind::Shieldbearer && Foe->HasShield() && Skill.bCounters && Step % 7 == 0) { Tap(A, TEXT("IA_Pull")); Cool = 0.8f; ++Step; return; }
	if (Dist > Reach + 0.5f) return;
	// v2: a Rimeshell's shell: the hammer out to crack it, as the glance hint tells a player (the chains come back by
	// themselves with the next chain move)
	// (-devBotNoHammer: a player who has not understood the hint: he never takes the hammer out himself)
	static const bool bNoHammer = FParse::Param(LGLaunch::Line(), TEXT("devBotNoHammer"));
	if (!bNoHammer && Foe->IsShelled() && A->HasHammer() && !A->IsHammerOut()) { Tap(A, TEXT("IA_Swap")); Cool = 0.35f; return; }
	// light, light, light, heavy; Ash Fury when it is full (not on an intact shell: FURY puts the hammer away)
	const bool bHeavy = Step % 4 == 3 && !bNoHook;
	Tap(A, bHeavy ? TEXT("IA_Heavy") : TEXT("IA_Light"));
	if (Step % 40 == 39 && !Foe->IsShelled()) Tap(A, TEXT("IA_Fury"));
	++Step;
	Cool = bHeavy ? 0.6f : Skill.TapEvery;
}

bool FLGChapterBot::Goal(FVector& At, FString& Kind, ALGEnemy*& Foe)
{
	ALGGameMode* M = Mode.Get();
	ALGCharacter* A = M ? M->GetArin() : nullptr;
	Foe = nullptr;
	if (!M || !A) return false;
	auto Nearest = [&](const TArray<TWeakObjectPtr<ALGEnemy>>& List)
	{
		float Best = 1e12f;
		for (const TWeakObjectPtr<ALGEnemy>& E : List)
			if (E.IsValid() && !E->IsDead())
			{
				const float D = FVector::DistSquared(E->GetActorLocation(), A->GetActorLocation());
				if (D < Best) { Best = D; Foe = E.Get(); }
			}
		return Foe != nullptr;
	};
	if (M->IsDirected())
	{
		ALGChapterDirector* D = M->GetDirector();
		if (!D->GetGoal(At, Kind)) return false;
		if (Kind == TEXT("fight")) { if (!Nearest(D->Alive())) return false; At = Foe->GetActorLocation(); }
		// finish: a goal past a hauled block goes over the block, end to end (the straight line to swing2's landing
		// reached the broken ledge 4-9 m beside the gorge's ice slab, and the stuck hop dropped Arin into the chasm)
		// (lg.BotR5: for every goal but a fight: r4 walked straight at the Cinderwood's seal, down into the ravine
		// beside the log, and the frame went black)
		if (Kind == TEXT("reach") || (LGUE3::BotOn() && Kind != TEXT("fight")))
			for (TActorIterator<ALGPullBlock> It(A->GetWorld()); It; ++It)
			{
				const FVector P = A->GetActorLocation(), B = It->GetActorLocation();
				if (!It->IsDone() || FVector::Dist2D(P, B) > 3000.f) continue;
				// (on the way to the goal, not behind Arin, or under him already: at the gorge's ledge the slab lies 45-75
				// degrees off the straight line)
				if (FVector::Dist2D(P, B) > 650.f && (FVector::Dist2D(P, B) > FVector::Dist2D(P, At) || FVector::DotProduct((B - P).GetSafeNormal2D(), (At - P).GetSafeNormal2D()) < 0.2f)) continue;
				const FVector Axis = It->GetActorForwardVector().GetSafeNormal2D() * 450.f;
				FVector Near = B - Axis, Far = B + Axis;
				if (FVector::Dist2D(Near, At) < FVector::Dist2D(Far, At)) Swap(Near, Far);
				// (on the near side: its near end, then its far end; within 3 m of the far end, the goal)
				if (FVector::Dist2D(P, At) > FVector::Dist2D(Far, At) + 300.f)
				{
					At = FVector::Dist2D(P, Near) > 300.f && FVector::Dist2D(P, Far) > FVector::Dist2D(Near, Far) ? Near : Far;
					// (a walk over the block, not the goal's own verb: a seal's burn stopped 5.5 m short of the log's
					// far end, still on the near side, and burned at nothing)
					if (LGUE3::BotOn()) Kind = TEXT("reach");
				}
				break;
			}
		// a goal past a gap: the anchor before it first
		// (only a post that takes him where he stands, ALGTetherAnchor::Offers. On the climb to the stone in
		// the village's first snow the goal lies past a ring he comes to from its landing's side: he walks, as a player must)
		if (Kind == TEXT("reach"))
			for (TActorIterator<ALGTetherAnchor> It(A->GetWorld()); It; ++It)
				if (FVector::Dist2D(It->GetLand(), At) < 900.f && FVector::Dist2D(A->GetActorLocation(), It->GetLand()) > 1000.f && FVector::Dist2D(A->GetActorLocation(), It->Ring()) < 4000.f && It->Offers(A->GetActorLocation()))
				{
					At = It->GetActorLocation();
					Kind = TEXT("use");
				}
		return true;
	}
	// Chapter I's stages
	auto Js = [](double X, double Z) { return LG::FromJs(X, 0.0, Z); };
	TArray<TWeakObjectPtr<ALGEnemy>> Foes;
	for (const TObjectPtr<ALGEnemy>& E : M->Foes) Foes.Add(E.Get());
	switch (M->GetStage())
	{
	case ELGStage::Arrival: case ELGStage::Father: At = Js(0.0, 17.6); Kind = TEXT("interact"); return true;
	case ELGStage::Attack: case ELGStage::Trial: case ELGStage::Boss: Kind = TEXT("fight"); if (!Nearest(Foes)) return false; At = Foe->GetActorLocation(); return true;
	case ELGStage::Gate:
		// (lg.R37Puzzles): the Bellward Seal: the kindle verb (burn, hook the crown, hold, FIRE up the chain)
		if (const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(M->GetWorld()); Seal && Seal->IsActive()) { At = Seal->GetActorLocation(); Kind = TEXT("kindle"); return true; }
		At = Js(0.0, -5.0); Kind = TEXT("surge"); return true;
	case ELGStage::Ascent: At = Js(0.0, -16.0); Kind = TEXT("reach"); return true; // -15 with a 2.5 m stop could halt short of the JsZ < -13 trigger
	case ELGStage::Altar: At = Js(0.0, -31.5); Kind = TEXT("interact"); return true;
	default: Kind = TEXT("wait"); return false;
	}
}

void FLGChapterBot::Tick(float Dt)
{
	ALGGameMode* M = Mode.Get();
	ALGCharacter* A = M ? M->GetArin() : nullptr;
	if (!M || !A || bWritten) return;
	Time += Dt;
	Cool -= Dt;
	if (GuardLeft > 0.f && (GuardLeft -= Dt) <= 0.f) A->BotRelease(FName(TEXT("IA_Guard")));
	TickTtk();
	Every(A, Dt);
	Retry(A, BeatName());
	// a fight frame waits up to 2.5 s for a blow to land (the hit-stop holds the world still on the contact, so
	// the frame shows the impact and is sharp), then falls back to holding the bot and the lens still
	if (ContactWait > 0.f && !PendingShot.IsEmpty())
	{
		const ULGHitStopSubsystem* Stop = A->GetWorld()->GetSubsystem<ULGHitStopSubsystem>();
		// (loop 14: taken just after the stop lets go, not inside it: the stop slows the world, so a burst spawned on
		// the contact was still its first few tiny sprites in the frame, "small spark sprites with no volume, debris or
		// snow kick-up")
		if (Stop && Stop->GetLongestFreeze() > 0.f)
		{
			ContactWait = 0.f; bAfterStop = true; CamHold = 1.f;
			// (named "-hit": the sheet prefers frames on a contact over ones that timed out waiting for one, loop 22)
			if (!PendingShot.EndsWith(TEXT("-hit.png"))) PendingShot = PendingShot.LeftChop(4) + TEXT("-hit.png");
		}
		else if ((ContactWait -= Dt) <= 0.f) CamHold = 0.55f;
	}
	if (bAfterStop)
	{
		const ULGHitStopSubsystem* Stop = A->GetWorld()->GetSubsystem<ULGHitStopSubsystem>();
		if (!Stop || Stop->GetLongestFreeze() <= 0.f) { bAfterStop = false; CamHold = 0.12f; }
	}
	if (ContactWait <= 0.f && !bAfterStop && CamHold > 0.f && !PendingShot.IsEmpty() && (CamHold -= Dt) <= 0.f)
	{
		// (a giant risen where the lens is fills the frame with its body: wait up to 1.5 s for it to clear, then let
		// that frame go)
		// (loop 18: and a fight frame waits while the lens looks steeply down or rolls, e.g. over Arin knocked into the
		// snow: such frames showed only a tilted snow slope)
		if (((bPendingUI && LensInsideGiant(A)) || LensBadlyTilted(A)) && InsideWaits < 3.f) { InsideWaits += 0.05f; CamHold = 0.05f; }
		else
		{
			// (a boss frame keeps the HUD: its named bar is part of what reads as a boss)
			if (InsideWaits < 3.f)
			{
				FScreenshotRequest::RequestScreenshot(PendingShot, bPendingUI, false);
				++ShotsTaken;
			}
			else UE_LOG(LogLastGod, Log, TEXT("ChapterBot: boss frame %s dropped after 3 s held: %s"), *FPaths::GetBaseFilename(PendingShot), *HoldWhy);
			InsideWaits = 0.f;
			PendingShot.Empty();
			QuitClock = 0.f;
		}
	}
	if (MaxShots > 0 && ShotsTaken >= MaxShots && PendingShot.IsEmpty() && (QuitClock += Dt) > 1.0f)
	{
		Write(false);
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	// frame and GPU time through the part (stat unit's numbers), after the first 3 s of loading and settling
	if (Time > 3.f)
	{
		FrameMs.Add(FApp::GetDeltaTime() * 1000.f);
		BeatFrames.Add(FApp::GetDeltaTime() * 1000.f);
		GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		// speed gate: Arin's ground speed while he moves in play, and every chasing foe's (cm/s)
		const UCharacterMovementComponent* AM = A->GetCharacterMovement();
		if (AM && AM->IsMovingOnGround() && !A->IsCinematic() && A->GetVelocity().Size2D() > 50.f) ArinSpeed.Add(A->GetVelocity().Size2D());
		// (and the strongest foe's time in each state through the beat: is a big one fighting or being kept down?)
		const ALGEnemy* Top = nullptr;
		for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
			if (!It->IsDead() && It->GetHealth() && (!Top || It->GetHealth()->GetMaxHealth() > Top->GetHealth()->GetMaxHealth())) Top = *It;
		if (Top && Top->GetHealth()->GetMaxHealth() >= 300.f)
		{
			BeatTopStates.FindOrAdd(static_cast<int32>(Top->GetFoeState())) += Dt;
			BeatTopName = FString::Printf(TEXT("%s kind %d hp %.0f"), *Top->GetName(), static_cast<int32>(Top->GetKind()), Top->GetHealth()->GetMaxHealth());
			if (Top->GetFoeState() == ELGFoeState::Stagger) { TopStaggerRun += Dt; BeatTopLongest = FMath::Max(BeatTopLongest, TopStaggerRun); BeatTopTimerMin = FMath::Min(BeatTopTimerMin, Top->GetStateTimer()); BeatTopTimerMax = FMath::Max(BeatTopTimerMax, Top->GetStateTimer()); } else TopStaggerRun = 0.f;
		}
		for (TActorIterator<ALGEnemy> It(A->GetWorld()); It; ++It)
			if (!It->IsDead() && It->GetFoeState() == ELGFoeState::Chase && !It->IsShoved() && It->GetVelocity().Size2D() > 20.f) FoeSpeed.Add(It->GetVelocity().Size2D());
	}
	Settle += Dt;
	// beats: log each one's time and deaths
	const FString Beat = BeatName();
	const int32 AttackStarts = ALGEnemy::AttackStarts();
	LastAttackStarts = AttackStarts;
	if (Beat != LastBeat)
	{
		if (!LastBeat.IsEmpty())
		{
			TSharedPtr<FJsonObject> B = MakeShared<FJsonObject>();
			B->SetStringField(TEXT("id"), LastBeat);
			B->SetNumberField(TEXT("start"), FMath::RoundToInt(BeatStart * 10.f) / 10.0);
			B->SetNumberField(TEXT("seconds"), FMath::RoundToInt((Time - BeatStart) * 10.f) / 10.0);
			B->SetNumberField(TEXT("deaths"), BeatDeaths);
			// "fought the first boss without dying"): how much of Arin's health the beat took, and the boss's health
			// when the beat started (the fight's length is seconds above
			B->SetNumberField(TEXT("hp_lost"), FMath::RoundToInt(BeatHpLost));
			B->SetNumberField(TEXT("hits_taken"), BeatHits);
			// attacks the foes started in the beat (wind-ups), for attacks per minute
			B->SetNumberField(TEXT("foe_attacks"), ALGEnemy::AttackStarts() - BeatAttacksAt);
			B->SetNumberField(TEXT("foe_guards"), ALGEnemy::Guards() - BeatGuardsAt);
			B->SetNumberField(TEXT("foe_punishes"), ALGEnemy::Punishes() - BeatPunishesAt);
			B->SetNumberField(TEXT("foe_dodges"), ALGEnemy::Dodges() - BeatDodgesAt);
			B->SetNumberField(TEXT("boss_answers"), ALGEnemy::BossAnswers() - BeatAnswersAt);
			B->SetNumberField(TEXT("hits_landed"), ALGEnemy::Landed() - BeatLandedAt);
			if (BeatTopStates.Num())
			{
				static const TCHAR* Names[] = { TEXT("idle"), TEXT("chase"), TEXT("windup"), TEXT("strike"), TEXT("recover"), TEXT("stagger"), TEXT("air"), TEXT("down"), TEXT("getup"), TEXT("finished"), TEXT("dead"), TEXT("held") };
				TSharedPtr<FJsonObject> St = MakeShared<FJsonObject>();
				for (const TPair<int32, float>& P : BeatTopStates) St->SetNumberField(P.Key >= 0 && P.Key < 12 ? Names[P.Key] : TEXT("other"), FMath::RoundToInt(P.Value * 10.f) / 10.0);
				B->SetObjectField(TEXT("top_foe_states"), St);
				B->SetStringField(TEXT("top_foe"), BeatTopName);
				B->SetNumberField(TEXT("top_longest_stagger"), FMath::RoundToInt(BeatTopLongest * 10.f) / 10.0);
				B->SetNumberField(TEXT("top_stagger_timer_min"), BeatTopTimerMin);
				B->SetNumberField(TEXT("top_stagger_timer_max"), BeatTopTimerMax);
			}
			// each foe's time to kill (from the bot's first swing at it), and its rolls, parries and counters
			B->SetArrayField(TEXT("ttk"), BeatTtk);
			B->SetNumberField(TEXT("rolls"), BeatRolls);
			B->SetNumberField(TEXT("parry_tries"), BeatParryTries);
			B->SetNumberField(TEXT("counters"), BeatCounters);
			if (bBeatForced) B->SetBoolField(TEXT("forced"), true);
			// perf gate (Tools/perf_gate.py): the beat's frame times
			if (BeatFrames.Num())
			{
				TArray<float> V = BeatFrames;
				V.Sort();
				int32 Over = 0;
				for (float X : V) Over += X > 50.f ? 1 : 0;
				TSharedPtr<FJsonObject> F = MakeShared<FJsonObject>();
				F->SetNumberField(TEXT("n"), V.Num());
				F->SetNumberField(TEXT("p95"), FMath::RoundToInt(V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * 0.95f))] * 10.f) / 10.0);
				F->SetNumberField(TEXT("p99"), FMath::RoundToInt(V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * 0.99f))] * 10.f) / 10.0);
				F->SetNumberField(TEXT("max"), FMath::RoundToInt(V.Last() * 10.f) / 10.0);
				F->SetNumberField(TEXT("over50"), Over);
				B->SetObjectField(TEXT("frame_ms"), F);
			}
			Beats.Add(MakeShared<FJsonValueObject>(B));
			UE_LOG(LogLastGod, Log, TEXT("ChapterBot: %s done in %.1f s (%d deaths)"), *LastBeat, Time - BeatStart, BeatDeaths);
		}
		// (not on a death's respawn at an earlier beat's checkpoint, which left the run after the first death in the
		// Thornwarden's fight: the retries the gate's --max-deaths allows were never played. The beat moved back)
		const ALGGameMode* QM = Mode.Get();
		const int32 BeatNow = QM && QM->GetDirector() && QM->IsDirected() ? QM->GetDirector()->BeatIndex() : -1;
		const bool bRespawned = BeatNow >= 0 && LastBeatIndex >= 0 && BeatNow < LastBeatIndex;
		if (bRespawned && LastBeat == QuitAfter) UE_LOG(LogLastGod, Log, TEXT("ChapterBot: back to beat %d after a death in %s: plays it again (-devBotQuitAfter waits for the beat after it)"), BeatNow + 1, *LastBeat);
		LastBeatIndex = BeatNow;
		if (!QuitAfter.IsEmpty() && LastBeat == QuitAfter && !bRespawned)
		{
			Write(false);
			FGenericPlatformMisc::RequestExit(false);
			return;
		}
		LastBeat = Beat;
		BeatStart = ForceClock = Time;
		bExposedShot = false;
		bBeatForced = false;
		ShotsInBeat = 0;
		BeatDeaths = 0;
		BeatHpLost = 0.f;
		BeatHits = 0;
		BeatAttacksAt = ALGEnemy::AttackStarts();
		BeatGuardsAt = ALGEnemy::Guards();
		BeatPunishesAt = ALGEnemy::Punishes();
		BeatDodgesAt = ALGEnemy::Dodges();
		BeatAnswersAt = ALGEnemy::BossAnswers();
		BeatLandedAt = ALGEnemy::Landed();
		BeatTopStates.Reset();
		BeatFrames.Reset();
		BeatTopLongest = TopStaggerRun = 0.f;
		BeatTopTimerMin = 99.f; BeatTopTimerMax = -99.f;
		BeatTtk.Reset();
		BeatRolls = BeatParryTries = BeatCounters = 0;
		bInvulnerable = false;
		Settle = 0.f;
	}
	// Arin's health lost in this beat (a respawn's refill is not counted as a gain)
	if (const ULGHealthComponent* H = A->GetHealth())
	{
		const float Now = H->GetHealth();
		if (LastHp >= 0.f && Now < LastHp - 0.01f) { BeatHpLost += LastHp - Now; ++BeatHits; }
		LastHp = Now;
	}
	// the end of the part
	const bool bDirectedDone = M->IsDirected() && M->GetDirector()->IsFinished();
	const bool bChapterOneDone = !M->IsDirected() && M->GetStage() == ELGStage::Complete;
	if (bDirectedDone || bChapterOneDone)
	{
		A->BotMove(FVector2D::ZeroVector);
		if (Settle > 1.f) Write(true);
		return;
	}
#if !UE_BUILD_SHIPPING
	// Chapter One's shrine is the mandir's played scene, and the bot had no code for it. Its Altar goal below taps the
	// ember: that takes the fire, and from then the ember answers nothing until the lamps, the bell, the blades and the
	// bow are done (ALGGameMode::Interact), so the chapter never ended. Once the fire is in his hand the mandir walk's
	// own steps play the scene to the east gate, where the chapter goes on (LGMandirWalk::BotPlay; through the scene's
	// holds too, so before the line below). A walk that stops early ends the run with its report: never a loop at the
	// ember
	if (!M->IsDirected() && M->GetStage() == ELGStage::Altar && Settle >= 0.6f)
	{
		const int32 Plays = LGMandirWalk::BotPlay(M, Dt);
		if (Plays > 0)
		{
			if (!bMandirWalk) { bMandirWalk = true; Assists.Add(TEXT("the mandir played by its walk's own steps")); }
			StuckFor = 0.f;
			ForceClock = Time;
			LastPos = A->GetActorLocation();
			return;
		}
		if (Plays < 0)
		{
			Assists.Add(TEXT("the mandir's walk stopped early: the run ends at the shrine"));
			UE_LOG(LogLastGod, Warning, TEXT("ChapterBot: the mandir's walk stopped early (see its ABORTED line): the run ends at the shrine, %.0f s into the Altar"), Time - BeatStart);
			Write(false);
			FGenericPlatformMisc::RequestExit(false);
			return;
		}
	}
#endif
	if (A->IsCinematic() || (M->GetDirector() && M->GetDirector()->InCutscene()) || Settle < 0.6f) { A->BotMove(FVector2D::ZeroVector); LastPos = A->GetActorLocation(); return; }
	// assists, counted: three deaths in one beat make Arin unkillable for the rest of it; five minutes in one beat ends it
	// (the three deaths are this beat's own over the whole part, DiedIn: a boss whose checkpoint is an earlier beat
	// counts too)
	// 1.0.41 store capture (-devCaptureAlive, compiled out of Shipping): the same refill
	// from the first blow, so a boss fight is filmed into its later phases; foes' speed and timing untouched
#if !UE_BUILD_SHIPPING
	static const bool bCaptureAlive = FParse::Param(LGLaunch::Line(), TEXT("devCaptureAlive"));
	if (bCaptureAlive && !bInvulnerable) { bInvulnerable = true; Assists.Add(FString::Printf(TEXT("capture: unkillable in %s"), *Beat)); UE_LOG(LogLastGod, Log, TEXT("ChapterBot: assist: %s"), *Assists.Last()); }
#endif
	// (both said in the log as well.) (-devBotNoAssist: he stays mortal, to count how many tries a fight takes)
	static const bool bNoAssist = FParse::Param(LGLaunch::Line(), TEXT("devBotNoAssist"));
	if (!bNoAssist && (BeatDeaths >= 3 || DiedIn.FindRef(Beat) >= 3) && !bInvulnerable) { bInvulnerable = true; Assists.Add(FString::Printf(TEXT("invulnerable from death 3 in %s"), *Beat)); UE_LOG(LogLastGod, Log, TEXT("ChapterBot: assist: %s"), *Assists.Last()); }
	if (bInvulnerable && A->GetHealth()->GetFraction() < 0.5f) A->GetHealth()->ResetHealth();
	FVector At;
	FString Kind;
	ALGEnemy* Foe = nullptr;
	const bool bGoal = Goal(At, Kind, Foe);
	if (Time - ForceClock > 300.f && bGoal)
	{
		Assists.Add(FString::Printf(TEXT("forced the end of %s after 5 min (%s)"), *Beat, *Kind));
		++Forced;
		// (the beat's own clock runs on: its time in the report is the whole wait)
		ForceClock = Time;
		bBeatForced = true;
		if (Foe)
		{
			if (M->IsDirected())
				for (const TWeakObjectPtr<ALGEnemy>& E : M->GetDirector()->Alive())
					if (E.IsValid()) E->GetHealth()->ApplyDamage(1e5f);
		}
		else if (Kind == TEXT("use") || Kind == TEXT("surge") || Kind == TEXT("kindle"))
		{
			// the piece at the goal does its job: the block to its place, the seal burned, Arin over the gap
			for (TActorIterator<ALGPuzzleActor> It(A->GetWorld()); It; ++It)
				if (FVector::Dist2D(It->GetActorLocation(), At) < 200.f)
				{
					if (ALGPullBlock* Block = Cast<ALGPullBlock>(*It)) Block->ForcePlace();
					else if (ALGTetherAnchor* Post = Cast<ALGTetherAnchor>(*It)) A->SetActorLocation(Post->GetLand() + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics);
					else It->Open();
				}
		}
		else if (Kind == TEXT("puzzle"))
		{
			// the puzzle in play solves itself (logged as forced)
			if (ALGChapterPuzzle* P = ALGChapterPuzzle::FindActive(A->GetWorld())) P->ForceSolve(true);
		}
		else if (Kind == TEXT("strike"))
		{
			for (TActorIterator<ALGTitheLantern> It(A->GetWorld()); It; ++It)
				if (!It->IsBroken() && FVector::Dist2D(It->GetActorLocation(), At) < 300.f) It->Break(A->GetActorLocation());
		}
		// (There the game's own placing finds the ground)
		else if (!M->IsDirected()) M->PlaceArinJs(At.Y / 100.0, -At.X / 100.0, A->GetActorRotation().Yaw, true);
		else A->SetActorLocation(At + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (!bGoal) { A->BotMove(FVector2D::ZeroVector); LastPos = A->GetActorLocation(); return; }
	// between fights, the way a player would: a chest, a pot or an unlit cairn within 25 m comes first
	if (Kind != TEXT("fight") && !(Kind == TEXT("kindle") && GateHands()))
		if (AActor* L = Loot(A, Dt))
		{
			At = L->GetActorLocation();
			Kind = Cast<ALGChest>(L) ? TEXT("interact") : Cast<ALGBreakable>(L) ? TEXT("strike") : TEXT("cairn");
		}
	// -devBotShots (the Part 1 screenshots): a frame 3.5 s into every fight, and 12 s and 25 s into a boss
	if (bShots && Kind == TEXT("fight") && Foe)
	{
		const float In = Time - BeatStart;
		// a second frame 9 s into every fight, and bosses at 7, 16, 25 and 34 s plus the moment a weak point opens
		const int32 Want = Foe->IsBoss() ? (In >= 37.f ? 6 : In >= 31.f ? 5 : In >= 25.f ? 4 : In >= 19.f ? 3 : In >= 13.f ? 2 : In >= 7.f ? 1 : 0) : (In >= 9.5f ? 3 : In >= 6.5f ? 2 : In >= 3.5f ? 1 : 0);
		// (the bot turns the camera to its target in one frame, which no player's camera does: it holds the camera
		// still for 0.4 s first, or the frame is one motion-blur smear)
		// (not while a boss is under the ice: a frame of an empty lake)
		if (Want > ShotsInBeat && PendingShot.IsEmpty() && !Foe->IsHidden())
		{
			ShotsInBeat = Want;
			PendingShot = FPaths::Combine(Dir, FString::Printf(TEXT("shot-%s-%s-%d.png"), *Part, *Beat, Want));
			bPendingUI = Foe->IsBoss();
			CamHold = 0.f;
			// (a boss frame waits longer for a blow to land: at 2.5 s many showed Arin standing still at range)
			ContactWait = Foe->IsBoss() ? 4.f : 2.5f;
		}
		// a boss's own blow landing (its slam, sweep or wave), once per attack, taken on the spot
		else if (Foe->IsBoss() && !Foe->IsHidden() && Foe->GetFoeState() == ELGFoeState::Strike && Foe->GetAttackTime() > 0.12f && Foe->GetAttackTime() < 0.4f && Time - LastAttackShot > 6.f && PendingShot.IsEmpty() && AttackShots < 3)
		{
			LastAttackShot = Time;
			PendingShot = FPaths::Combine(Dir, FString::Printf(TEXT("shot-%s-%s-%d.png"), *Part, *Beat, 7 + AttackShots++));
			bPendingUI = true;
			// (0.1 s, not at once: the lock camera is still turning on the blow and the temporal AA smeared the frame
			// radially, loop 19 "a full-screen radial smear")
			CamHold = 0.1f;
		}
		else if (Foe->IsBoss() && Foe->IsExposed() && !bExposedShot && PendingShot.IsEmpty())
		{
			bExposedShot = true;
			PendingShot = FPaths::Combine(Dir, FString::Printf(TEXT("shot-%s-%s-weak.png"), *Part, *Beat));
			bPendingUI = true;
			// (held still like the others: a turning lens smeared the Thornwarden's core, loop 4)
			CamHold = 0.55f;
		}
	}
	// (holding for a frame: no new input, so neither Arin nor the lens is mid-roll when it is taken)
	// (but while it waits for a giant to stand clear it keeps fighting, or the giant only walks closer)
	if (ContactWait <= 0.f && CamHold > 0.f && !PendingShot.IsEmpty() && InsideWaits <= 0.f) { A->BotMove(FVector2D::ZeroVector); LastPos = A->GetActorLocation(); return; }
	if (ThumbRunsOn(A, Dt)) return;
	if (Kind != TEXT("kindle")) KindleStep = 0;
	if (Kind == TEXT("fight") && Foe) Fight(A, Foe, Dt);
	else if (Kind == TEXT("kindle")) Kindle(A, At, Dt);
	else if (Kind == TEXT("puzzle")) Puzzle(A, Dt);
	else if (Kind == TEXT("interact"))
	{
		// (v2: the lesson after Veyr leaves the hammer out, and under lg.QAHammer a chain move does not stow it: put it
		// away first, as a player's HAMMER tap would; hv2d stood at the altar pulling for 35 minutes)
		if (A->IsHammerOut() && Cool <= 0.f) { Tap(A, TEXT("IA_Swap")); Cool = 0.35f; }
		// (or from where the thing itself stops him, if the prompt stands there: at Seyra's hearth he ran against the ring's
		// stones 2.4 m from its middle and was set down on the fire; a player presses at 4 m)
		else if ((Steer(A, At, 140.f, Dt) <= 160.f || (StuckFor > 0.4f && M->GetDirector() && !M->GetDirector()->GetPrompt().IsEmpty())) && Cool <= 0.f) { Tap(A, TEXT("IA_Pull")); Cool = 1.2f; }
	}
	else if (Kind == TEXT("strike"))
	{
		// from about two metres: closer in, the lash passes over a lantern on the ground; every third blow a heavy
		if (Steer(A, At, 210.f, Dt) <= 260.f && Cool <= 0.f) { Face(A, At); Tap(A, ++Step % 3 == 0 ? TEXT("IA_Heavy") : TEXT("IA_Light")); Cool = 0.6f; }
	}
	else if (Kind == TEXT("surge"))
	{
		if (CloseBurn()) { if (Steer(A, At, 150.f, Dt) <= 190.f && Cool <= 0.f) { FaceBeside(A, At); Tap(A, TEXT("IA_Surge")); Cool = 1.5f; LogCloseBurn(A, At); } }
		else if (Steer(A, At, 550.f, Dt) <= 600.f && Cool <= 0.f) { Face(A, At); Tap(A, TEXT("IA_Surge")); Cool = 1.5f; }
	}
	else if (Kind == TEXT("use"))
	{
		// a block: walk up to it (the haul reaches 14 m); an anchor: stop short of the gap (it reaches 20 m) and face the post
		bool bAnchor = false;
		for (TActorIterator<ALGTetherAnchor> It(A->GetWorld()); It; ++It)
			if (FVector::Dist2D(It->GetActorLocation(), At) < 100.f) bAnchor = true;
		const float Stop = bAnchor ? 1550.f : 700.f;
		if (Steer(A, At, Stop, Dt) <= Stop + 50.f && Cool <= 0.f)
		{
			Face(A, At);
			Tap(A, TEXT("IA_Pull"));
			Cool = 2.0f;
		}
	}
	// (a place to reach may count within 1.8 or 2 m only. Tests/bot_reach_test.py holds every chapter's radius to this
	// stop)
	else Steer(A, At, Kind == TEXT("cairn") || Kind == TEXT("reach") ? 150.f : 250.f, Dt);
	LastPos = A->GetActorLocation();
}

bool FLGChapterBot::GateHands()
{
	static const bool bOn = FParse::Param(LGLaunch::Line(), TEXT("devBotGateHands"));
	return bOn;
}

const FString& FLGChapterBot::GateOnly()
{
	static const FString Only = [] { FString V; FParse::Value(LGLaunch::Line(), TEXT("devBotGateOnly="), V); return V.ToLower(); }();
	return Only;
}

void FLGChapterBot::GatePress(ALGCharacter* A, const TCHAR* Action)
{
	const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(A->GetWorld());
	const bool bTautWas = Seal && Seal->IsTaut();
	Tap(A, Action);
	++HandPresses;
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: gate hands: press %d %s at %.1f s, %.1f m from the ring, stick %.1f, taut %d -> %d, hint level %d"), HandPresses, Action, KindleClock,
		Seal ? FVector::Dist2D(Seal->Ring(), A->GetActorLocation()) / 100.f : -1.f, A->GetMoveInput().Size(), bTautWas ? 1 : 0, Seal && Seal->IsTaut() ? 1 : 0, Seal ? Seal->HintLevel() : -1);
}

void FLGChapterBot::HandsAtGate(ALGCharacter* A, const FVector& At, float Dt)
{
	using P = LGCore::BotSkill::EProfile;
	const ALGBellwardSeal* Seal = ALGBellwardSeal::Find(A->GetWorld());
	const float D = FVector::Dist2D(At, A->GetActorLocation());
	HandWait -= Dt;
	HandWalk -= Dt;
	// the camera of a phone player looks where he walks
	if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && CamHold <= 0.f) PC->SetControlRotation(FRotator(-12.f, FMath::FixedTurn(PC->GetControlRotation().Yaw, (At - A->GetActorLocation()).Rotation().Yaw, 120.f * Dt), 0.f));
	if (!GateOnly().IsEmpty())
	{
		// up to the wall, then his one button, again and again; a pause every fifth time, as one looks what it did
		A->BotMove(D > 130.f ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
		if (D > 320.f || HandWait > 0.f) return;
		const bool bPull = GateOnly() == TEXT("pull"), bNone = GateOnly() == TEXT("none");
		if ((bNone && KindleClock < 60.f) || (bPull && !Seal->Reaches(A))) return;
		GatePress(A, GateOnly() == TEXT("fire") ? TEXT("IA_Surge") : bPull ? TEXT("IA_Pull") : TEXT("IA_Light"));
		HandWait = FMath::FRandRange(0.6f, 1.6f) + (HandPresses % 5 == 0 ? 2.5f : 0.f) + (bNone ? 3.f : 0.f);
		return;
	}
	if (Profile == P::Masher)
	{
		// the stick is never at rest, a press every quarter of a second: ATTACK, DODGE, FIRE, and PULL when it is lit
		if (HandWalk <= 0.f) { HandWalk = FMath::FRandRange(0.4f, 1.2f); HandWander = D > 400.f ? 0.f : FMath::FRandRange(-70.f, 70.f); }
		const FVector2D S(FMath::Sin(FMath::DegreesToRadians(HandWander)), FMath::Cos(FMath::DegreesToRadians(HandWander)));
		A->BotMove(S);
		if (HandWait > 0.f) return;
		HandWait = 0.25f;
		const float R = FMath::FRand();
		const bool bLit = Seal->Reaches(A);
		GatePress(A, R < 0.5f ? TEXT("IA_Light") : R < 0.62f ? TEXT("IA_Roll") : R < 0.8f ? TEXT("IA_Surge") : bLit ? TEXT("IA_Pull") : TEXT("IA_Light"));
		return;
	}
	if (Profile == P::Casual)
	{
		// he has read "PULL the crown ring, then FIRE": he does the one and then the other, as fast as a thumb goes from button to button
		switch (HandStep)
		{
		case 0: // walks up while he reads
			if (D > 600.f) { A->BotMove(FVector2D(0.f, 1.f)); return; }
			A->BotMove(FVector2D::ZeroVector);
			if (HandWait > 0.f || !Seal->Reaches(A)) return;
			GatePress(A, TEXT("IA_Pull"));
			HandWait = FMath::FRandRange(0.45f, 0.95f);
			HandStep = 1;
			return;
		case 1:
			A->BotMove(FVector2D::ZeroVector);
			if (HandWait > 0.f) return;
			GatePress(A, TEXT("IA_Surge"));
			++HandTries;
			HandStep = 2;
			HandWait = FMath::FRandRange(2.f, 3.5f); // looks what happened
			return;
		default: // it did not work: a few steps, FIRE alone every third time, then again; slower as he looks harder
			A->BotMove(HandWait > 1.2f && D > 250.f ? FVector2D(0.f, 0.6f) : FVector2D::ZeroVector);
			if (HandWait > 0.f || (!Seal->IsWallClosed() && FMath::FRand() < 0.9f)) return;
			if (HandTries % 3 == 2) { GatePress(A, TEXT("IA_Surge")); ++HandTries; HandWait = 5.f; return; }
			GatePress(A, TEXT("IA_Pull"));
			HandWait = FMath::FRandRange(0.45f, 0.95f) + 0.12f * HandTries;
			HandStep = 1;
			return;
		}
	}
	// average (and the rest): the thumb on the stick, up to the wall and against it; ATTACK, ATTACK, FIRE, into the fire; then the lit PULL on the run, FIRE after it
	A->BotMove(D > 130.f || HandStep >= 4 ? FVector2D(0.f, 1.f) : FVector2D::ZeroVector);
	if (D > 320.f && HandStep == 0) return;
	if (HandWait > 0.f) return;
	switch (HandStep)
	{
	case 0: case 1: case 2: GatePress(A, TEXT("IA_Light")); ++HandStep; HandWait = 0.5f; return;
	case 3: GatePress(A, TEXT("IA_Surge")); ++HandStep; HandWait = FMath::FRandRange(3.5f, 5.f); return;  // runs against the burning wall
	case 4: if (!Seal->Reaches(A)) return; GatePress(A, TEXT("IA_Pull")); ++HandStep; HandWait = FMath::FRandRange(0.5f, 1.3f); return;
	default:
		GatePress(A, TEXT("IA_Surge"));
		++HandTries;
		HandStep = HandTries % 3 == 0 ? 0 : 4;
		HandWait = FMath::FRandRange(2.5f, 4.5f);
		return;
	}
}

void FLGChapterBot::Kindle(ALGCharacter* A, const FVector& At, float Dt)
{
	// the Bellward Seal the way a player finds it: FIRE at the wall first (it grows back from the crown), then
	// PULL the crown's ring, hold still until the chain settles (1 s), FIRE up the taut chain. The seal logs the solve
	ALGBellwardSeal* Seal = ALGBellwardSeal::Find(A->GetWorld());
	if (!Seal) return;
	KindleClock += Dt;
	if (GateHands()) { HandsAtGate(A, At, Dt); return; }
	switch (KindleStep)
	{
	case 0: // the plain answer, which fails
		if (CloseBurn() ? (Steer(A, At, 150.f, Dt) <= 190.f && Cool <= 0.f) : (Steer(A, At, 650.f, Dt) <= 700.f && Cool <= 0.f))
		{
			if (CloseBurn()) { FaceBeside(A, At); LogCloseBurn(A, At); } else Face(A, At);
			Tap(A, TEXT("IA_Surge"));
			Cool = 0.5f;
			KindleStep = 1;
			KindleClock = 0.f;
		}
		break;
	case 1: // the wall grows back from the crown
		A->BotMove(FVector2D::ZeroVector);
		if ((Seal->IsWallClosed() && KindleClock > 1.f) || KindleClock > 6.f) { KindleStep = 2; KindleClock = 0.f; }
		break;
	case 2: // hook the crown's ring (up to 16 m, facing it; 1.0.50, -devBotBurnClose: from the wall itself, looking past it)
		if (CloseBurn() ? (Steer(A, At, 150.f, Dt) <= 190.f && Cool <= 0.f) : (Steer(A, At, 650.f, Dt) <= 700.f && Cool <= 0.f))
		{
			if (CloseBurn())
			{
				FaceBeside(A, Seal->Ring());
				UE_LOG(LogLastGod, Log, TEXT("ChapterBot: close pull from %.0f cm of the crown's ring, facing %.0f degrees off it"), FVector::Dist2D(Seal->Ring(), A->GetActorLocation()),
					FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, ((Seal->Ring() - A->GetActorLocation()) * FVector(1, 1, 0)).Rotation().Yaw)));
			}
			else Face(A, Seal->Ring());
			KindlePush = A->GetMoveInput();
			Tap(A, TEXT("IA_Pull"));
			Cool = 0.5f;
			KindleStep = 3;
			KindleClock = 0.f;
		}
		break;
	case 3: // hold still while it settles, then FIRE (-devBotBurnClose: the thumb stays on the stick for half a second more)
		A->BotMove(ThumbDown() || (CloseBurn() && KindleClock < 0.5f) ? KindlePush : FVector2D::ZeroVector);
		if (!Seal->IsTaut() && KindleClock > 0.3f) { KindleStep = 2; Cool = 1.f; KindleClock = 0.f; break; }
		if (Seal->IsSettled() && KindleClock > 1.25f) { Tap(A, TEXT("IA_Surge")); KindleStep = 4; KindleClock = 0.f; }
		break;
	default: // the ember runs; if the gate is still shut after 4 s, hook again
		A->BotMove(ThumbDown() ? KindlePush : FVector2D::ZeroVector);
		if (KindleClock > 4.f && Seal->IsActive()) { KindleStep = 2; KindleClock = 0.f; }
		break;
	}
}

void FLGChapterBot::Puzzle(ALGCharacter* A, float Dt)
{
	// Chapter One's puzzles the way a player who has worked them out plays them: the piece's own next step
	ALGChapterPuzzle* P = ALGChapterPuzzle::FindActive(A->GetWorld());
	FVector At, FaceAt;
	float Stop = 200.f;
	FName Action = NAME_None;
	if (!P || !P->BotStep(A, At, Stop, FaceAt, Action)) { A->BotMove(FVector2D::ZeroVector); return; }
	const float D = Steer(A, At, Stop, Dt);
	if (D > Stop + 60.f || Action.IsNone() || Cool > 0.f) return;
	Face(A, FaceAt);
	Tap(A, *Action.ToString());
	Cool = 1.6f;
}

AActor* FLGChapterBot::Loot(ALGCharacter* A, float Dt)
{
	// the one it is on: done, or given up after 12 s (out of reach: on a ledge, behind a wall)
	if (AActor* Cur = Detour.Get())
	{
		const ALGChest* C = Cast<ALGChest>(Cur);
		const ALGBreakable* B = Cast<ALGBreakable>(Cur);
		const ALGCheckpoint* K = Cast<ALGCheckpoint>(Cur);
		const bool bDone = (C && C->IsOpened()) || (B && B->IsBroken()) || (K && K->IsLit());
		DetourFor += Dt;
		if (!bDone && DetourFor < 12.f) return Cur;
		if (!bDone) ++LootSkipped;
		Used.Add(Cur);
		Detour.Reset();
	}
	// a look around twice a second (the way-there traces are not free)
	if ((ScanCool -= Dt) > 0.f) return nullptr;
	ScanCool = 0.5f;
	AActor* Best = nullptr;
	float BestD = 2500.f;
	auto Consider = [&](AActor* X)
	{
		if (Used.Contains(X)) return;
		const FVector D = X->GetActorLocation() - A->GetActorLocation();
		if (FMath::Abs(D.Z) > 400.f) return;
		const float Dist = D.Size2D();
		if (Dist >= BestD) return;
		// not across a chasm: the ground every 2 m of the straight way there is no more than 3 m below both ends
		const FVector From = A->GetActorLocation() - FVector(0, 0, 90.f), To = X->GetActorLocation();
		const float Floor = FMath::Min(From.Z, To.Z) - 300.f;
		for (float T = 200.f; T < Dist; T += 200.f)
		{
			const FVector P = FMath::Lerp(From, To, T / Dist);
			FHitResult Hit;
			if (!A->GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 500.f), P - FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic)) || Hit.ImpactPoint.Z < Floor) return;
		}
		// (lg.BotR5: and no wall or rock face across the way: r4 walked into the Rimegorge's cliff after a chest on
		// the ledge above it and stood wedged in the dark for 10 s)
		if (LGUE3::BotOn())
		{
			FHitResult Wall;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBotLoot), false, A);
			Q.AddIgnoredActor(X);
			const FVector S0 = A->GetActorLocation() + FVector(0, 0, 30.f), S1 = X->GetActorLocation() + FVector(0, 0, 90.f);
			if (A->GetWorld()->SweepSingleByChannel(Wall, S0, S1, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.f, 55.f), Q) && Wall.ImpactNormal.Z < 0.5f && Wall.Distance < Dist - 120.f) return;
			// (and in plain sight from his chest: a chest on a ledge behind a rock face passed the sweep, which slid up the slope)
			if (A->GetWorld()->LineTraceTestByChannel(A->GetActorLocation() + FVector(0, 0, 50.f), X->GetActorLocation() + FVector(0, 0, 60.f), ECC_Visibility, Q)) return;
			if (D.Z > 180.f) return;
		}
		BestD = Dist;
		Best = X;
	};
	for (TActorIterator<ALGChest> It(A->GetWorld()); It; ++It) if (!It->IsOpened()) Consider(*It);
	for (TActorIterator<ALGBreakable> It(A->GetWorld()); It; ++It) if (!It->IsBroken() && !It->IsA<ALGTitheLantern>()) Consider(*It);
	for (TActorIterator<ALGCheckpoint> It(A->GetWorld()); It; ++It) if (!It->IsLit()) Consider(*It);
	Detour = Best;
	DetourFor = 0.f;
	return Best;
}

void FLGChapterBot::Write(bool bFinished)
{
	if (bWritten) return;
	bWritten = true;
	ALGGameMode* M = Mode.Get();
	TSharedPtr<FJsonObject> R = MakeShared<FJsonObject>();
	R->SetStringField(TEXT("part"), Part);
	R->SetNumberField(TEXT("chapter"), M ? M->GetChapter() : 0);
	R->SetBoolField(TEXT("finished"), bFinished);
	R->SetNumberField(TEXT("seconds"), FMath::RoundToInt(Time * 10.f) / 10.0);
	R->SetNumberField(TEXT("deaths"), Deaths);
	R->SetStringField(TEXT("skill"), UTF8_TO_TCHAR(LGCore::BotSkill::Name(Profile)));
	// the mode the part was played on (the difficulty runs read deaths per mode from these reports)
	R->SetStringField(TEXT("difficulty"), UTF8_TO_TCHAR(LGCore::Difficulty::Name(ULGSaveSubsystem::Difficulty(M))));
	R->SetNumberField(TEXT("rolls"), Rolls);
	R->SetNumberField(TEXT("parry_tries"), ParryTries);
	R->SetNumberField(TEXT("counters"), Counters);
	R->SetNumberField(TEXT("r36"), ALGEnemy::R36Combat() ? 1 : 0);
	R->SetNumberField(TEXT("teleports_when_stuck"), Teleports);
	R->SetNumberField(TEXT("forced_beats"), Forced);
	R->SetNumberField(TEXT("loot_given_up"), LootSkipped);
	if (FrameMs.Num())
	{
		auto Stats = [](TArray<float> V)
		{
			V.Sort();
			float Sum = 0.f;
			for (float X : V) Sum += X;
			TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("mean"), FMath::RoundToInt(Sum / V.Num() * 100.f) / 100.0);
			O->SetNumberField(TEXT("p95"), FMath::RoundToInt(V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * 0.95f))] * 100.f) / 100.0);
			// perf gate: the tail and the hitches
			O->SetNumberField(TEXT("p99"), FMath::RoundToInt(V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * 0.99f))] * 100.f) / 100.0);
			O->SetNumberField(TEXT("max"), FMath::RoundToInt(V.Last() * 100.f) / 100.0);
			int32 Over = 0;
			for (float X : V) Over += X > 50.f ? 1 : 0;
			O->SetNumberField(TEXT("over50"), Over);
			return O;
		};
		R->SetObjectField(TEXT("frame_ms"), Stats(FrameMs));
		R->SetObjectField(TEXT("gpu_ms"), Stats(GpuMs));
	}
	{
		// speed gate (Tools/speed_gate.py): p50, p95 and max of Arin's moving ground speed and the chasing foes'
		auto Spread = [](TArray<float> V)
		{
			TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			V.Sort();
			auto At = [&V](float Q) { return V.Num() ? FMath::RoundToInt(V[FMath::Min(V.Num() - 1, FMath::FloorToInt(V.Num() * Q))]) : 0; };
			O->SetNumberField(TEXT("p50"), At(0.5f));
			O->SetNumberField(TEXT("p95"), At(0.95f));
			O->SetNumberField(TEXT("max"), V.Num() ? FMath::RoundToInt(V.Last()) : 0);
			O->SetNumberField(TEXT("samples"), V.Num());
			return O;
		};
		TSharedPtr<FJsonObject> Sp = MakeShared<FJsonObject>();
		Sp->SetObjectField(TEXT("arin_cms"), Spread(ArinSpeed));
		Sp->SetObjectField(TEXT("foe_chase_cms"), Spread(FoeSpeed));
		R->SetObjectField(TEXT("speed"), Sp);
		TSharedPtr<FJsonObject> Rej = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& P : ALGEnemy::DefendRejects()) Rej->SetNumberField(P.Key, P.Value);
		R->SetObjectField(TEXT("defend_rejects"), Rej);
	}
	TArray<TSharedPtr<FJsonValue>> As;
	for (const FString& S : Assists) As.Add(MakeShared<FJsonValueString>(S));
	R->SetArrayField(TEXT("assists"), As);
	R->SetArrayField(TEXT("beats"), Beats);
	TSharedPtr<FJsonObject> C = MakeShared<FJsonObject>();
	if (const ULGProgressSubsystem* P = M ? M->GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr)
	{
		for (const TPair<FString, int32>& It : P->Counts) C->SetNumberField(It.Key, It.Value);
		C->SetNumberField(TEXT("sap_held"), P->Sap);
	}
	R->SetObjectField(TEXT("counts"), C);
	// the camera numbers (ULGCameraGuard, measured on the final view) and the retries
	R->SetNumberField(TEXT("ue3"), LGUE3::On() ? 1 : 0);
	R->SetNumberField(TEXT("bot_r5"), LGUE3::BotOn() ? 1 : 0);
	R->SetNumberField(TEXT("hops_refused"), HopsRefused);
	R->SetNumberField(TEXT("every_frames"), EveryN);
	R->SetArrayField(TEXT("retries"), Retries);
	R->SetNumberField(TEXT("vk_trim_skipped"), GLGVkTrimSkipped ? 1 : 0); // the trim left out (LastGod.cpp)
	{
		// the HD tier (LGPacks: on-demand pack lgtier) and chapter packs, and the cooked size of Arin's skin colour
		// map: 512 on the base textures, 2048 with the HD tier mounted
		int32 Chapters = 0;
		const FString Packs = LGPacks::Summary(Chapters);
		R->SetNumberField(TEXT("hd_wanted"), LGPacks::HDWanted() ? 1 : 0);
		R->SetNumberField(TEXT("hd_on"), LGPacks::HDOn() ? 1 : 0);
		R->SetNumberField(TEXT("chapter_packs_mounted"), Chapters);
		R->SetStringField(TEXT("packs"), Packs);
		// (the legacy World-group arin_Skin_BaseColor is not what draws; read the skin colour map the
		// material on Arin's mesh actually samples at this quality level, e.g. T_Arin_Skin_BaseColor_v38)
		int32 SkinPx = 0;
		FString SkinName;
		if (const ALGCharacter* Arin = M ? M->GetArin() : nullptr)
			if (const USkeletalMeshComponent* ArinBody = Arin->GetMesh())
				for (int32 I = 0; I < ArinBody->GetNumMaterials(); ++I)
				{
					const UMaterialInterface* Mat = ArinBody->GetMaterial(I);
					if (!Mat || !Mat->GetName().Contains(TEXT("Skin"))) continue;
					TArray<UTexture*> SkinTextures;
					Mat->GetUsedTextures(SkinTextures);
					for (const UTexture* T : SkinTextures)
						if (const UTexture2D* T2 = Cast<UTexture2D>(T); T2 && T2->GetName().Contains(TEXT("Skin")) && T2->GetName().Contains(TEXT("BaseColor")) && T2->GetSizeX() > SkinPx)
						{
							SkinPx = T2->GetSizeX();
							SkinName = T2->GetName();
						}
				}
		R->SetNumberField(TEXT("arin_skin_px"), SkinPx);
		R->SetStringField(TEXT("arin_skin_tex"), SkinName);
		// Wave 2: frames with face morphs set (the Android CPU morph path's cost is per frame): play should stay ~0
		R->SetNumberField(TEXT("morph_play_frames"), ULGFaceComponent::MorphPlayFrames);
		R->SetNumberField(TEXT("morph_cut_frames"), ULGFaceComponent::MorphCutFrames);
	}
	if (const ULGCameraGuard* G = M ? ULGCameraGuard::Get(M) : nullptr)
	{
		const FLGCamStats& S = G->Stats();
		TSharedPtr<FJsonObject> Cam = MakeShared<FJsonObject>();
		auto R2 = [](double V) { return FMath::RoundToDouble(V * 100.0) / 100.0; };
		Cam->SetNumberField(TEXT("play_s"), R2(S.PlaySeconds));
		Cam->SetNumberField(TEXT("play_frames"), S.PlayFrames);
		Cam->SetNumberField(TEXT("inside_s"), R2(S.InsideSeconds));
		Cam->SetNumberField(TEXT("inside_frames"), S.InsideFrames);
		Cam->SetNumberField(TEXT("inside_episodes"), S.InsideEpisodes);
		Cam->SetNumberField(TEXT("near_s"), R2(S.NearSeconds));
		Cam->SetNumberField(TEXT("behind_s"), R2(S.BehindSeconds));
		Cam->SetNumberField(TEXT("behind_episodes"), S.BehindEpisodes);
		Cam->SetNumberField(TEXT("guard_s"), R2(S.GuardSeconds));
		Cam->SetNumberField(TEXT("head_hidden_frames"), S.HeadHiddenFrames);
		Cam->SetNumberField(TEXT("boss_s"), R2(S.BossSeconds));
		Cam->SetNumberField(TEXT("boss_arin_hidden_s"), R2(S.BossHiddenSeconds));
		Cam->SetNumberField(TEXT("boss_arin_small_s"), R2(S.BossSmallSeconds));
		TArray<TSharedPtr<FJsonValue>> Ep;
		for (const FString& E : S.Episodes) Ep.Add(MakeShared<FJsonValueString>(E));
		Cam->SetArrayField(TEXT("episodes"), Ep);
		TArray<TSharedPtr<FJsonValue>> Shots;
		int32 SpeakerShots = 0, SeenShots = 0, FaceShots = 0;
		for (const FLGCamStats::FShot& Sh : S.Shots)
		{
			TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("scene"), Sh.Scene);
			O->SetNumberField(TEXT("shot"), Sh.Index);
			O->SetNumberField(TEXT("start"), R2(Sh.Start));
			O->SetNumberField(TEXT("length"), R2(Sh.Length));
			O->SetNumberField(TEXT("fixed_s"), R2(Sh.Fixed));
			double Spoken = 0.0, Seen = 0.0;
			TSharedPtr<FJsonObject> Sp = MakeShared<FJsonObject>();
			for (const TPair<FString, FVector2D>& P : Sh.Spoken)
			{
				Spoken += P.Value.X;
				Seen += P.Value.Y;
				TArray<TSharedPtr<FJsonValue>> V = { MakeShared<FJsonValueNumber>(R2(P.Value.X)), MakeShared<FJsonValueNumber>(R2(P.Value.Y)) };
				Sp->SetArrayField(P.Key, V);
			}
			O->SetObjectField(TEXT("spoken_seen_s"), Sp);
			// the face test's seconds per speaker
			double FaceSeen = 0.0;
			TSharedPtr<FJsonObject> Fs = MakeShared<FJsonObject>();
			for (const TPair<FString, float>& P : Sh.FaceSeenS) { FaceSeen += P.Value; Fs->SetNumberField(P.Key, R2(P.Value)); }
			O->SetObjectField(TEXT("face_seen_s"), Fs);
			O->SetBoolField(TEXT("face_seen"), Spoken >= 0.5 && FaceSeen >= 0.6 * Spoken);
			TArray<TSharedPtr<FJsonValue>> NB;
			for (const FString& N : Sh.NoBody) NB.Add(MakeShared<FJsonValueString>(N));
			O->SetArrayField(TEXT("no_body"), NB);
			// a shot with a speaker on screen for at least 0.5 s of its lines is judged: seen for 60% of that time passes
			const bool bJudged = Spoken >= 0.5;
			O->SetBoolField(TEXT("judged"), bJudged);
			O->SetBoolField(TEXT("speaker_seen"), bJudged && Seen >= 0.6 * Spoken);
			if (bJudged) { ++SpeakerShots; if (Seen >= 0.6 * Spoken) ++SeenShots; if (FaceSeen >= 0.6 * Spoken) ++FaceShots; }
			Shots.Add(MakeShared<FJsonValueObject>(O));
		}
		Cam->SetArrayField(TEXT("shots"), Shots);
		Cam->SetNumberField(TEXT("shots_total"), S.Shots.Num());
		Cam->SetNumberField(TEXT("speaker_shots"), SpeakerShots);
		Cam->SetNumberField(TEXT("speaker_seen_shots"), SeenShots);
		// the player-eye numbers
		Cam->SetNumberField(TEXT("r6"), LGUE3::R6On() ? 1 : 0);
		Cam->SetNumberField(TEXT("face_seen_shots"), FaceShots);
		Cam->SetNumberField(TEXT("arin_hidden_s"), R2(S.ArinHiddenSeconds));
		Cam->SetNumberField(TEXT("arin_cut_s"), R2(S.ArinCutSeconds));
		Cam->SetNumberField(TEXT("arin_vis_mean"), S.PlaySeconds > 0.0 ? R2(S.ArinVisSum / S.PlaySeconds) : 0.0);
		Cam->SetNumberField(TEXT("boss_vis_mean"), S.BossSeconds > 0.0 ? R2(S.BossVisSum / S.BossSeconds) : 0.0);
		Cam->SetNumberField(TEXT("boss_hidden6_s"), R2(S.BossHidden6Seconds));
		TSharedPtr<FJsonObject> Miss = MakeShared<FJsonObject>();
		for (const TPair<FString, int32>& P : S.FaceMiss) Miss->SetNumberField(P.Key, P.Value);
		Cam->SetObjectField(TEXT("face_miss_frames"), Miss);
		Cam->SetNumberField(TEXT("r7"), LGUE3::R7On() ? 1 : 0);
		Cam->SetNumberField(TEXT("buried_play_s"), R2(S.BuriedPlaySeconds));
		Cam->SetNumberField(TEXT("buried_cine_s"), R2(S.BuriedCineSeconds));
		Cam->SetNumberField(TEXT("hand_fx_s"), R2(S.HandFxSeconds));
		// the scene face check (the phone's Shipping build logs nothing): pass counts and one row per spoken line
		{
			int32 FL = 0, FB = 0, FA = 0;
			TArray<FString> Rows;
			G->FaceCheckReport(FL, FB, FA, Rows);
			TSharedPtr<FJsonObject> Fc = MakeShared<FJsonObject>();
			Fc->SetNumberField(TEXT("lines"), FL);
			Fc->SetNumberField(TEXT("pass_before"), FB);
			Fc->SetNumberField(TEXT("pass_after"), FA);
			TArray<TSharedPtr<FJsonValue>> Rv;
			for (const FString& Row : Rows) Rv.Add(MakeShared<FJsonValueString>(Row));
			Fc->SetArrayField(TEXT("rows"), Rv);
			Cam->SetObjectField(TEXT("face_check"), Fc);
		}
		R->SetObjectField(TEXT("camera"), Cam);
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot camera: play %.0f s; lens inside Arin %.1f s (%d stretches), near %.1f s, behind a surface %.1f s (%d stretches); guard %.1f s; boss %.0f s, Arin hidden %.1f s, small %.1f s; cutscene shots %d, with a speaker %d, speaker seen %d"),
			S.PlaySeconds, S.InsideSeconds, S.InsideEpisodes, S.NearSeconds, S.BehindSeconds, S.BehindEpisodes, S.GuardSeconds, S.BossSeconds, S.BossHiddenSeconds, S.BossSmallSeconds, S.Shots.Num(), SpeakerShots, SeenShots);
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot r6 (lg.R6 %d): Arin under half seen %.1f s, cut off %.1f s, seen %.2f on average; boss %.0f s, Arin under half seen %.1f s, seen %.2f; faces seen in %d of %d speaker shots"),
			LGUE3::R6On() ? 1 : 0, S.ArinHiddenSeconds, S.ArinCutSeconds, S.PlaySeconds > 0.0 ? S.ArinVisSum / S.PlaySeconds : 0.0, S.BossSeconds, S.BossHidden6Seconds, S.BossSeconds > 0.0 ? S.BossVisSum / S.BossSeconds : 0.0, FaceShots, SpeakerShots);
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot r7 (lg.R7 %d): lens buried in a mesh %.1f s in play, %.1f s in cutscenes; an effect at a fist %.1f s"), LGUE3::R7On() ? 1 : 0, S.BuriedPlaySeconds, S.BuriedCineSeconds, S.HandFxSeconds);
	}
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	if (!EveryLines.IsEmpty()) FFileHelper::SaveStringToFile(EveryLines, *FPaths::Combine(Dir, FString::Printf(TEXT("frames-%s.jsonl"), *Part)));
#endif
	FString Out;
	const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(R.ToSharedRef(), W);
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
	FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, FString::Printf(TEXT("bot-%s.json"), *Part)));
#endif
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: %s %s in %.0f s, %d deaths, %d teleports, %d forced"), *Part, bFinished ? TEXT("finished") : TEXT("stopped"), Time, Deaths, Teleports, Forced);
}

void FLGChapterBot::Every(ALGCharacter* A, float Dt)
{
	if (EveryStep <= 0.f) return;
	EveryClock += Dt;
	// (not over a fight frame the bot is waiting to take: one screenshot request at a time)
	if (EveryClock < EveryStep || !PendingShot.IsEmpty()) return;
	EveryClock = FMath::Fmod(EveryClock, EveryStep);
	++EveryN;
	// (the first shot's engine frame, so FoeDefence / FuryOn lines map to seconds of the footage)
	if (EveryN == 1) UE_LOG(LogLastGod, Log, TEXT("ChapterBot: first every-frame shot at frame %llu"), (unsigned long long)GFrameCounter);
	const FString Beat = BeatName();
	const FString Name = FString::Printf(TEXT("f%05d-%s-%06.1f-%s.png"), EveryN, *Part, Time, *Beat);
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, TEXT("every"), Name), true, false);
	if (const ULGCameraGuard* G = ULGCameraGuard::Get(A))
	{
		const ULGCameraGuard::FFrameNote& N = G->LastNote();
		// (the Mardun mist report): the boss's box on screen too, so a frame check can say whether he and Arin
		// both stay readable through his fight
		FString BossBox = TEXT("null");
		if (ALGGameMode* M = Mode.Get(); M && M->GetDirector())
			if (APlayerController* PC = A->GetController<APlayerController>())
				for (const TWeakObjectPtr<ALGEnemy>& E : M->GetDirector()->Alive())
					if (E.IsValid() && E->IsBoss() && !E->IsHidden())
					{
						FVector O, X;
						E->GetActorBounds(true, O, X);
						int32 Vw = 0, Vh = 0;
						PC->GetViewportSize(Vw, Vh);
						FVector2D Lo(1e9, 1e9), Hi(-1e9, -1e9);
						int32 Front = 0;
						for (int32 C = 0; C < 8; ++C)
						{
							const FVector P = O + FVector((C & 1) ? X.X : -X.X, (C & 2) ? X.Y : -X.Y, (C & 4) ? X.Z : -X.Z);
							FVector2D Sp;
							if (Vw > 0 && Vh > 0 && PC->ProjectWorldLocationToScreen(P, Sp, true)) { ++Front; Lo = FVector2D(FMath::Min(Lo.X, Sp.X / Vw), FMath::Min(Lo.Y, Sp.Y / Vh)); Hi = FVector2D(FMath::Max(Hi.X, Sp.X / Vw), FMath::Max(Hi.Y, Sp.Y / Vh)); }
						}
						if (Front >= 4) BossBox = FString::Printf(TEXT("[%.4f,%.4f,%.4f,%.4f]"), Lo.X, Lo.Y, Hi.X, Hi.Y);
						break;
					}
		EveryLines += FString::Printf(TEXT("{\"f\":\"%s\",\"t\":%.2f,\"beat\":\"%s\",\"cine\":%d,\"scene\":\"%s\",\"shot\":%d,\"speaker\":\"%s\",\"subject\":\"%s\",\"seen\":%d,\"lens_head\":%.1f,\"guard\":%d,\"head_hidden\":%d,\"box\":[%.4f,%.4f,%.4f,%.4f],\"pos\":[%.0f,%.0f,%.0f],\"lens\":[%.0f,%.0f,%.0f],\"head\":[%.0f,%.0f,%.0f],\"face\":%d,\"why\":\"%s\",\"angle\":%.0f,\"blur\":%.1f,\"vis\":%.2f,\"vis_in\":%.2f,\"fix\":%d,\"r7\":%d,\"buried\":%d,\"hidden\":%d,\"handfx\":%d,\"handfx_name\":\"%s\",\"vfx\":\"%s\",\"boss_box\":%s}\n"),
			*Name, Time, *Beat, N.bCine ? 1 : 0, *N.Scene, N.Shot, *N.Speaker, *N.Subject, N.bSeen ? 1 : 0, N.LensHead, N.bGuard ? 1 : 0, N.bHeadHidden ? 1 : 0,
			N.BoxMin.X, N.BoxMin.Y, N.BoxMax.X, N.BoxMax.Y, A->GetActorLocation().X, A->GetActorLocation().Y, A->GetActorLocation().Z,
			N.Lens.X, N.Lens.Y, N.Lens.Z, N.Head.X, N.Head.Y, N.Head.Z, N.bFace ? 1 : 0, *N.FaceWhy, N.FaceAngle, N.BlurPx, N.Vis, N.VisIn, N.bR6Fix ? 1 : 0,
			LGUE3::R7On() ? 1 : 0, N.bBuried ? 1 : 0, N.Hidden, N.HandFx, *N.HandFxName, *N.VfxName, *BossBox);
	}
}

void FLGChapterBot::Retry(ALGCharacter* A, const FString& Beat)
{
	ALGGameMode* M = Mode.Get();
	if (!M) return;
	const bool bScene = A->IsCinematic() || (M->GetDirector() && M->GetDirector()->InCutscene());
	// a forced defeat that far into a named beat, once
	if (const float* At = DefeatAt.Find(Beat); At && !DefeatDone.Contains(Beat) && Beat == LastBeat && Time - BeatStart >= *At && !bScene)
	{
		DefeatDone.Add(Beat);
		RetryBeat = Beat;
		RetryFrom = Time;
		UE_LOG(LogLastGod, Log, TEXT("ChapterBot: forced defeat %.1f s into %s"), Time - BeatStart, *Beat);
		M->OnArinDefeated();
		return;
	}
	// the retry is over when that beat's fight is going again: the beat back, no scene, its boss (if any) up
	if (RetryFrom < 0.f || Time - RetryFrom < 3.f || Beat != RetryBeat || bScene) return;
	bool bBossBeat = false, bBossUp = false;
	if (M->GetDirector())
		for (const TWeakObjectPtr<ALGEnemy>& E : M->GetDirector()->Alive())
			if (E.IsValid() && E->IsBoss()) { bBossBeat = true; bBossUp = !E->IsHidden(); }
	if (bBossBeat && !bBossUp) return;
	TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("beat"), RetryBeat);
	O->SetNumberField(TEXT("defeat_at"), FMath::RoundToDouble(RetryFrom * 10.0) / 10.0);
	O->SetNumberField(TEXT("seconds"), FMath::RoundToDouble((Time - RetryFrom) * 10.0) / 10.0);
	O->SetNumberField(TEXT("skipped_scenes"), M->GetDirector() ? M->GetDirector()->GetRetrySkips() : 0);
	Retries.Add(MakeShared<FJsonValueObject>(O));
	UE_LOG(LogLastGod, Log, TEXT("ChapterBot: retry of %s took %.1f s (defeat at %.1f s, fight again at %.1f s)"), *RetryBeat, Time - RetryFrom, RetryFrom, Time);
	RetryFrom = -1.f;
}
