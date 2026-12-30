// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Veyr, the Hollow Warden, in three phases. The rules are
// engine-free in LGCore/LGVeyr.h (Tests/LGGameplayTests.cpp checks them); this is ALGEnemy playing them: the turns at
// 65% and 30%, the phase attacks and their tells (the feint's false flare, the red sweep arc, the howl's drag and its
// shockwave ring), the chest hollow PULL opens after a survived howl (LGFoes.cpp, OnTetherHooked) and a retry at the phase
// reached (ALGGameMode's Boss stage).
#include "LGEnemy.h"
#include "LGCore/LGFoeStrings.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGFX.h"
#include "LGFilmMarks.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHelpRuntime.h"
#include "LGHUD.h"
#include "LGTouch.h"
#include "LGCore/LGRules.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

using LGCore::VeyrFight;

namespace
{
	TAutoConsoleVariable<int32> CVarR39Veyr(TEXT("lg.R39Veyr"), 1, TEXT("1.0.31: Veyr in three phases (feint; follow-up and red sweep; the howl and his open chest), turns at 65% and 30%, a retry at the phase reached; 0 plays him as 1.0.30"));
	TAutoConsoleVariable<int32> CVarVeyrFair(TEXT("lg.VeyrFair"), 1, TEXT("1.0.50: Veyr can be beaten by an ordinary player (LGCore/LGVeyr.h, \"fair\"): his first leap 9 s into the fight, health x1.1, one blow at a time, heartwood at his turns, DODGE lit before his blows, one button after a defeat; Godslayer: the first leap only; 0: 1.0.49's fight and page"));
	const FLinearColor VeyrAmber(1.f, 0.55f, 0.12f), VeyrRed(1.f, 0.12f, 0.04f), VeyrPale(0.75f, 0.85f, 1.f);
	const int32 VeyrArcMarks = 9, VeyrRingMarks = 16;
}

bool ALGEnemy::VeyrPhased()
{
	static const int32 Cmd = [] { int32 V = -1; FParse::Value(LGLaunch::Line(), TEXT("devR39Veyr="), V); return V; }();
	return Cmd >= 0 ? Cmd != 0 : CVarR39Veyr.GetValueOnGameThread() != 0;
}

bool ALGEnemy::VeyrFairOn() { return CVarVeyrFair.GetValueOnGameThread() != 0 && VeyrPhased(); }

bool ALGEnemy::VeyrFair(const UObject* Ctx) { return VeyrFairOn() && LGHelp::For(Ctx) != LGCore::Help::EFor::None; }

float ALGEnemy::VeyrBlowIn() const
{
	if (Kind != ELGFoeKind::Veyr || IsDead()) return -1.f;
	using BMv = LGCore::BossMoves;
	float In = -1.f; // (his own seconds)
	// (the vanish strike goes on with the last swing's bHit: it falls only where that swing never did, and only then is it a blow)
	const float VanishBlow = 0.06f;
	if (BossMove == BMv::EMove::LeapSmash) In = BossMoveStep == 0 ? BMv::LeapTell + BossMoveWait - BossMoveT + BMv::LeapAir : FMath::Max(0.f, BMv::LeapAir - BossMoveT);
	else if (BossMove == BMv::EMove::Grab) In = GrabCatchIn();
	else if (BossMove == BMv::EMove::Vanish) In = BossMoveStep >= 1 && !bHit ? BMv::VanishGone - BossMoveT + BMv::VanishStrike + VanishBlow : -1.f;
	else if ((BossMove == BMv::EMove::None || BossMove == BMv::EMove::Dodge || BossMove == BMv::EMove::Reposition) && (State == ELGFoeState::Windup || State == ELGFoeState::Strike) && !bHit)
	{
		const VeyrFight::EAttack Atk = static_cast<VeyrFight::EAttack>(VeyrAttack);
		const float Falls = Atk == VeyrFight::EAttack::Sweep || Atk == VeyrFight::EAttack::Howl ? 0.12f : 0.06f;
		In = State == ELGFoeState::Windup ? FMath::Max(0.f, Timer) + Falls : FMath::Max(0.f, Falls - AttackTime);
		// (a swing he breaks off with a leap or a step out of a beating goes on when he lands: 0.1 s later it fell, unannounced.
		// The light counts that way in; a step takes 0.5 s, a leap about 0.75)
		if (BossMove != BMv::EMove::None) In = FMath::Max(In, (BossMove == BMv::EMove::Dodge ? 0.5f : 0.75f) + Falls - BossMoveT);
	}
	if (In < 0.f) return -1.f;
	// (the phase's pace, not CustomTimeDilation: a hit-stop holds that at 0 for a moment)
	const float Speed = FMath::Max(0.05f, BMv::SpeedScale(BMv::PhaseFor(GetHealthFraction())) * UGameplayStatics::GetGlobalTimeDilation(this));
	// (ALGEnemy::Tick takes at most 0.05 s of a picture: on a slow phone his clock runs behind, and the light came too early)
	const float Pace = VeyrFight::RealPace(Speed, VeyrFrame);
	// (his flight is the movement's and is not cut)
	if (BossMove == BMv::EMove::LeapSmash) return BossMoveStep == 0 ? FMath::Max(0.f, BMv::LeapTell + BossMoveWait - BossMoveT) / Pace + BMv::LeapAir / Speed : FMath::Max(0.f, BMv::LeapAir / Speed - BossMoveT / Pace);
	return In / Pace;
}

void ALGEnemy::TickVeyrDodge()
{
	ALGCharacter* A = Arin();
	if (!A || !A->GetHealth() || A->GetHealth()->IsDead() || !VeyrFairOn()) return;
	VeyrFrame += (FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.25f) - VeyrFrame) * 0.2f;
	const float In = A->IsSeized() || VeyrState.InTurn() ? -1.f : VeyrBlowIn();
	VeyrDodges.Tick(In, A->IsDodging(), A->GetHealth()->GetHealth());
	// (once he rolls it is answered)
	const bool bLit = !A->IsDodging() && VeyrFight::DodgeLit(In, LGHelp::For(this), LGHelp::Defeats(this), VeyrDodges.Evades);
#if !UE_BUILD_SHIPPING
	// (QA: how long before each blow the light came: the same for all of them, or it lies)
	const bool bNear = In >= 0.f && In <= VeyrFight::LitWithin;
	if (bNear && VeyrNearFor < 0.f)
	{
		VeyrNearFor = 0.f;
		VeyrNearWhat = InBossMove() && BossMove != LGCore::BossMoves::EMove::Dodge && BossMove != LGCore::BossMoves::EMove::Reposition ? UTF8_TO_TCHAR(LGCore::BossMoves::Name(BossMove)) : UTF8_TO_TCHAR(VeyrFight::Name(static_cast<VeyrFight::EAttack>(VeyrAttack)));
	}
	else if (bNear) VeyrNearFor += FApp::GetDeltaTime();
	else if (VeyrNearFor >= 0.f)
	{
		UE_LOG(LogLastGod, Log, TEXT("VeyrBlow: %s %s %.2f s after it came near, DODGE lit %d, rolled out of %d, at %.2f s"), *VeyrNearWhat, bHit || InBossMove() || State == ELGFoeState::Recover ? TEXT("fell") : TEXT("ended"),
			VeyrNearFor + FApp::GetDeltaTime(), bVeyrNearLit ? 1 : 0, VeyrDodges.Evades, GetWorld()->GetTimeSeconds());
		VeyrNearFor = -1.f;
		bVeyrNearLit = false;
	}
	bVeyrNearLit |= bLit;
#endif
	if (!bLit) return;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr) T->AskDodge();
}

void ALGEnemy::StartVeyrPhase(int32 InPhase)
{
	VeyrState.StartAt(InPhase);
	Phase = FMath::Min(VeyrState.Phase, 2);
	Health->ResetHealth(Health->GetMaxHealth());
	const float Want = VeyrFight::RetryHealth(VeyrState.Phase, Health->GetMaxHealth());
	if (Want < Health->GetMaxHealth()) Health->ApplyDamage(Health->GetMaxHealth() - Want);
	if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->NoteVeyrPhase(VeyrState.Phase);
	// (said once more where it is read: what he did to him is not lost)
	if (VeyrState.Phase > 1 && VeyrFair(this))
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("He is still wounded."), ULGProgressSubsystem::Ember, 2.f);
	UE_LOG(LogLastGod, Log, TEXT("Veyr: retry at phase %d (health %.0f of %.0f)"), VeyrState.Phase, Health->GetHealth(), Health->GetMaxHealth());
}

bool ALGEnemy::TickVeyr(float Dt, float Dist)
{
	ALGCharacter* A = Arin();
	const int32 Turned = VeyrState.OnHealth(GetHealthFraction());
	if (Turned > 0)
	{
		// the turn: he reels and roars, no blows for 3 s, a line, a camera kick; the objective shows the phase's rule
		Phase = FMath::Min(Turned, 2);
		KindAttack = NAME_None;
		ComboLeft = 0;
		bHeavy = false;
		ShowVeyrMarks(false, 0.f);
		SetState(ELGFoeState::Stagger, VeyrFight::TurnSeconds);
		if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(VeyrFight::TurnSeconds + 0.6f);
		if (!ShowPose(LGCore::FoePose::EMoment::Turn, VeyrFight::TurnSeconds / MindClock())) LGAnim::Play(this, TEXT("Foe_Heavy"), 2.3f); // (he roars for all of it, LGFoeBody.cpp; it was a swing that struck nothing)
		SetTell(30.f, VeyrPale);
		VeyrTurnFx = 0.f;
		const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 0.6f, 1.6f);
			FX->Spawn(TEXT("veyrFlame"), GetActorLocation() + FVector(0, 0, 120.f), GetActorRotation(), 1.f, 1.4f);
		}
		LGAudio::Play(this, Feet, { TEXT("burst") }, 1.f, 0.6f);
		if (A)
			if (ULGCameraRig* Rig = A->GetCameraRig()) { Rig->AddTrauma(0.45f); Rig->FovKick(-5.f); }
		// what he has won of him: heartwood at Arin's feet, while Veyr reels
		if (A && VeyrFair(this))
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
				P->SpawnOrbs(A->GetActorLocation() + (GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * VeyrFight::TurnOrbsM * 100.f, VeyrFight::TurnHeartwood, VeyrFight::TurnRage, 0);
		ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>();
		if (M) M->NoteVeyrPhase(Turned);
		if (ALGChapterDirector* D = M ? M->GetDirector() : nullptr) D->RunScene(Turned == 3 ? TEXT("veyr_turn3") : TEXT("veyr_turn2"));
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
			P->Toast(UTF8_TO_TCHAR(VeyrFight::Objective(Turned)), ULGProgressSubsystem::Ember, 3.f);
		UE_LOG(LogLastGod, Log, TEXT("Veyr: phase %d at %.0f%% health (the turn, %.0f s)"), Turned, GetHealthFraction() * 100.f, VeyrFight::TurnSeconds);
	}
	VeyrState.Tick(Dt);
	// the chest hollow closes again (no other code ticks Veyr's window)
	ExposedLeft = FMath::Max(0.f, ExposedLeft - Dt);
	if (VeyrState.InTurn())
	{
		// the hollow flame flares while he roars
		VeyrTurnFx += Dt;
		SetTell(20.f + 14.f * FMath::Sin(VeyrTurnFx * 9.f), VeyrPale);
		return true;
	}
	// a stand-off: Arin out of his reach (phase 2 and 3 answer it with the sweep)
	const bool bOut = Dist > 2.1f * BossReachScale() && Dist < VeyrFight::SweepReachM + 1.5f;
	VeyrStandOff = bOut && (State == ELGFoeState::Chase || State == ELGFoeState::Idle) ? VeyrStandOff + Dt : 0.f;
	// the howl drags Arin toward him through its wind-up; the marks grow toward the blow
	if (State == ELGFoeState::Windup && A)
	{
		const VeyrFight::EAttack Atk = static_cast<VeyrFight::EAttack>(VeyrAttack);
		const float U = WindupDuration > 0.f ? FMath::Clamp(AttackTime / WindupDuration, 0.f, 1.f) : 1.f;
		if (Atk == VeyrFight::EAttack::Howl)
		{
			const float Pull = VeyrFight::HowlPull(Dist, Dt);
			if (Pull > 0.f && !A->IsCinematic())
				A->AddActorWorldOffset((GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * Pull * 100.f, true);
			ShowVeyrMarks(true, U > 0.55f ? U : 0.f);
			SetTell(Rule(LGCore::FoeBrain::Howl) ? 35.f : 10.f + 25.f * U, VeyrRed); // (rule 10: the flame to strike, bright from the start)
		}
		else if (Atk == VeyrFight::EAttack::Sweep)
		{
			ShowVeyrMarks(false, 0.35f + 0.65f * U);
			SetTell(8.f + 24.f * U, VeyrRed);
		}
		else if (Atk == VeyrFight::EAttack::Feint)
			SetTell(4.f + 26.f * VeyrFight::FeintGlow(AttackTime), VeyrAmber);
		else
			SetTell(4.f + 22.f * U, VeyrAmber);
	}
	else if (State != ELGFoeState::Strike && !IsExposed()) ShowVeyrMarks(false, 0.f);
	// the chest hollow open after a survived howl: it burns bright while PULL can bind him
	if (IsExposed()) SetTell(24.f + 10.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 12.f), FLinearColor(1.f, 0.7f, 0.2f));
	return false;
}

bool ALGEnemy::WantsVeyrAttack(float Dist) const
{
	if (VeyrState.InTurn() || IsExposed()) return false;
	const float Reach = 2.1f * BossReachScale();
	if (Dist <= Reach) return true;
	// phase 3 opens with the howl, and it reaches anyone inside its 6 m
	if (VeyrState.Phase >= 3 && VeyrState.Swings % 4 == 0 && Dist <= VeyrFight::HowlRadiusM) return true;
	// phase 2 and 3: someone keeping out of reach draws the sweep
	return VeyrState.Phase >= 2 && Dist <= VeyrFight::SweepReachM + 1.f && VeyrStandOff >= VeyrFight::StandOffSeconds;
}

void ALGEnemy::StartVeyrAttack(float Dist)
{
	const bool bStandOff = Dist > 2.1f * BossReachScale();
	const bool bFair = VeyrFair(this);
	const VeyrFight::EAttack Atk = VeyrState.NextAttack(bStandOff, bFair);
	const VeyrFight::Tell T = VeyrFight::TellFor(Atk, LGCore::VeyrTuningFor(FMath::Min(VeyrState.Phase, 2), true).Windup);
	VeyrAttack = static_cast<uint8>(Atk);
	VeyrStandOff = 0.f;
	bVeyrBlowLanded = false;
	Choke = LGCore::FoeBrain::HowlChoke(); // (rule 10)
	KindAttack = NAME_None;
	// the sweep lunges in to its reach; the shockwave is the howl's end
	bLunge = Atk == VeyrFight::EAttack::Sweep && Dist > 2.4f;
	bHeavy = Atk == VeyrFight::EAttack::Howl;
	// his hammer swings in strings of 2-3 blows (LGCore/LGFoeStrings.h); 1.0.48: only the follow-up, two
	ComboLeft = FoeStringsOn() ? LGCore::FoeStrings::VeyrBlows(VeyrState.Phase, Atk, bFair) - 1 : (T.bFollowUp ? 1 : 0);
	StringBlow = 1;
	WindupDuration = T.Windup;
	++Swings;
	SetState(ELGFoeState::Windup, WindupDuration);
	AttackTime = 0.f;
	bHit = false;
	// (LGFoeBody.cpp: three seconds of one raised arm are a statue. He reaches out, rears back with the wind going into
	// his chest, and the hammer comes with the last of it)
	if (Atk == VeyrFight::EAttack::Howl) GatherSwing(TEXT("Foe_Heavy"), MindClip(0.65f + 0.6f), LGCore::FoePose::HowlSwingS);
	else PlaySwing(TEXT("Foe_Strike"), MindClip(0.32f + 0.6f));
	if (Atk == VeyrFight::EAttack::Howl)
	{
		// the roar: snow torn up round him while it drags
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("veyrFlame"), GetActorLocation() + FVector(0, 0, 150.f), GetActorRotation(), 1.f, 1.6f);
		LGAudio::Play(this, GetActorLocation(), { TEXT("burst") }, 0.8f, 0.5f);
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); P && VeyrState.Swings <= 1)
			P->Toast(Rule(LGCore::FoeBrain::Howl) ? (bFair ? FString(TEXT("Run in and strike the flame, or DODGE through the wave")) : FString(UTF8_TO_TCHAR(LGCore::FoeBrain::HowlLine))) : bFair ? FString(TEXT("The howl drags you in: DODGE through the wave")) : FString(TEXT("The Hollow Howl drags you in: break away, or jump the wave")), ULGProgressSubsystem::Ember, 2.6f);
	}
	UE_LOG(LogLastGod, Log, TEXT("Veyr: phase %d %s (%.2f s wind-up, %.1f m)"), VeyrState.Phase, UTF8_TO_TCHAR(VeyrFight::Name(Atk)), WindupDuration, Dist);
}

bool ALGEnemy::TickVeyrStrike(float Dt, float Dist)
{
	const VeyrFight::EAttack Atk = static_cast<VeyrFight::EAttack>(VeyrAttack);
	if (Atk != VeyrFight::EAttack::Sweep && Atk != VeyrFight::EAttack::Howl) return false;
	ALGCharacter* A = Arin();
	if (!A) return true;
	if (bLunge && AttackTime < 0.24f && Dist > 2.2f)
		AddActorWorldOffset((A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 700.f * Dt, true);
	if (!bHit && AttackTime >= 0.12f)
	{
		bHit = true;
		const float Lift = A->GetHeightAboveGround();
		const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
		if (Atk == VeyrFight::EAttack::Sweep)
		{
			const float Off = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, (A->GetActorLocation() - GetActorLocation()).Rotation().Yaw);
			if (FX) FX->Spawn(TEXT("crack"), Feet + GetActorForwardVector() * 300.f, GetActorRotation(), 0.8f, 1.2f);
			if (VeyrFight::SweepHits(Dist, Off, false, Lift))
			{
				const float Before = A->GetHealth()->GetHealth();
				A->ReceiveEnemyHit(this, VeyrFight::SweepDamage, true);
				bVeyrBlowLanded = A->GetHealth()->GetHealth() < Before;
			}
		}
		else
		{
			if (FX) FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 1.f, FMath::Clamp(GetActorScale3D().Z, 1.f, 3.f));
			LGAudio::Play(this, Feet, { TEXT("burst") }, 1.f, 0.8f);
			if (VeyrFight::ShockHits(Dist, Lift))
			{
				const float Before = A->GetHealth()->GetHealth();
				A->ReceiveEnemyHit(this, VeyrFight::ShockDamage, true);
				bVeyrBlowLanded = A->GetHealth()->GetHealth() < Before;
			}
		}
		ShowVeyrMarks(Atk == VeyrFight::EAttack::Howl, 0.f);
	}
	if (Timer > 0.f) return true;
	float Rest = LGCore::VeyrTuningFor(FMath::Min(VeyrState.Phase, 2), true).Recover;
	if (Atk == VeyrFight::EAttack::Sweep && !bVeyrBlowLanded)
	{
		// a missed sweep: the axe bites the snow and he wrenches it out, his back to Arin
		Rest += VeyrFight::SweepMissStuck;
		if (Rule(LGCore::FoeBrain::Openings)) SpinLeft = SpinS * MindClock(); // (the missed swing carries him round, TickPose)
		else SetActorRotation(GetActorRotation() + FRotator(0.f, SpinDeg, 0.f));
		UE_LOG(LogLastGod, Log, TEXT("Veyr: the sweep missed, %.1f s with his back turned"), Rest);
	}
	else if (Atk == VeyrFight::EAttack::Howl && !bVeyrBlowLanded)
	{
		// the howl survived: his chest hollow opens
		ExposedLeft = VeyrFight::ChestSeconds;
		Rest = VeyrFight::ChestSeconds;
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("His chest hollow is open"), ULGProgressSubsystem::Ember, 2.4f);
		UE_LOG(LogLastGod, Log, TEXT("Veyr: the howl survived, his chest open %.1f s"), VeyrFight::ChestSeconds);
	}
	bHeavy = false;
	bPunished = false;
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->OnStrikeFinished(true);
	SetState(ELGFoeState::Recover, Rest);
	AttackTime = 0.f;
	ShowRest(); // (LGFoeBody.cpp)
	return true;
}

void ALGEnemy::ShowVeyrMarks(bool bRing, float Glow)
{
	if (Glow <= 0.f)
	{
		for (UStaticMeshComponent* C : VeyrMarks) if (C) C->SetVisibility(false);
		return;
	}
	if (VeyrMarks.Num() == 0)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Cube || !Mat) return;
		for (int32 K = 0; K < VeyrRingMarks; ++K)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Cube);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			C->SetupAttachment(GetRootComponent());
			C->RegisterComponent();
			C->CreateDynamicMaterialInstance(0, Mat);
			C->SetVisibility(false);
			LGFilm::GroundMark(C);
			VeyrMarks.Add(C);
		}
	}
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float Yaw = GetActorRotation().Yaw;
	const int32 N = bRing ? VeyrRingMarks : VeyrArcMarks;
	const float Radius = (bRing ? VeyrFight::ShockReachM : VeyrFight::SweepReachM) * 100.f;
	for (int32 K = 0; K < VeyrMarks.Num(); ++K)
	{
		UStaticMeshComponent* C = VeyrMarks[K];
		if (!C) continue;
		const bool bOn = K < N;
		C->SetVisibility(bOn);
		if (!bOn) continue;
		const float A = bRing ? 360.f * K / N : Yaw - VeyrFight::SweepArcDeg * 0.5f + VeyrFight::SweepArcDeg * K / (N - 1);
		const FVector Dir = FRotator(0.f, A, 0.f).Vector();
		FVector P = Feet + Dir * Radius;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGVeyrMark), false, this);
		P.Z = GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 200.f), P - FVector(0, 0, 400.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? Hit.ImpactPoint.Z + 3.f : Feet.Z + 3.f;
		C->SetWorldLocationAndRotation(P, FRotator(0.f, A + 90.f, 0.f));
		// (a 0.7 m dash across the line, so the arc reads as a line on the snow from the lens behind Arin)
		C->SetWorldScale3D(FVector(bRing ? 1.4f : 0.7f, 0.22f, 0.015f));
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0)))
			M->SetVectorParameterValue(TEXT("Glow"), FLinearColor(10.f * Glow, 1.2f * Glow, 0.25f * Glow));
	}
}
