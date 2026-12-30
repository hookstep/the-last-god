// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGComboComponent.h"
#include "LGSurgeFX.h"
#include "LGFlamesRuntime.h"
#include "LGCore/LGPoise.h"
#include "LGCore/LGPhone.h"
#include "LGTouch.h"
#include "LGHUD.h"
#include "LGCore/LGControlsWire.h"
#include "GameFramework/PlayerController.h"
#include "LGCameraGuard.h"
#include "LGMotion.h"
#include "LGSave.h"
#include "Components/PointLightComponent.h"
#include "Misc/App.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "LGGameplay.h"
#include "LastGod.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"
#include "LGData.h"
#include "LGEnemy.h"
#include "LGHitStopSubsystem.h"
#include "LGTetherComponent.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCore/LGMovePath.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraFunctionLibrary.h"
#include "LGFX.h"
#include "NiagaraComponent.h"

// every blow's impact, snow kick and shockwave came from a new Niagara component (created, registered, its render
// state and PSOs requested, then destroyed and collected): the hit frame's spike and the garbage behind the 61 s collection.
// From the world's pool instead, the warmed one reused (lg.FXPool 0: a new component each time, as before)
static TAutoConsoleVariable<int32> CVarFXPool(TEXT("lg.FXPool"), 1, TEXT("1.0.44: 1 takes the blows' impact effects from the Niagara pool; 0 makes a new component each time"), ECVF_Default);
static ENCPoolMethod LGImpactPool() { return CVarFXPool.GetValueOnGameThread() ? ENCPoolMethod::AutoRelease : ENCPoolMethod::None; }

// ---- adapter: the machine's callbacks into the component ----
void FLGComboHostAdapter::OnMoveStarted(const LGCore::MoveSpec& Move, double Keep) { Owner->HandleMoveStarted(Move, Keep); }
void FLGComboHostAdapter::OnMoveEnded(const LGCore::MoveSpec& Move, bool bInterrupted) { Owner->HandleMoveEnded(Move, bInterrupted); }
void FLGComboHostAdapter::OnSweep(const LGCore::MoveSpec& Move, int HeadIndex, int Pass, const LGCore::Vec3& Head, double) { Owner->HandleSweep(Move, HeadIndex, Pass, Head); }
void FLGComboHostAdapter::OnCrack(const LGCore::MoveSpec& Move, int, const LGCore::Vec3& Head) { Owner->HandleCrack(Move, Head); }
void FLGComboHostAdapter::OnArea(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area) { Owner->HandleArea(Move, Area); }
void FLGComboHostAdapter::OnFollowLeap(const LGCore::MoveSpec& Move) { Owner->HandleFollowLeap(Move); }
void FLGComboHostAdapter::OnTired(const LGCore::MoveSpec& Move) { Owner->HandleTired(Move); }

namespace
{
	// Ash Fury
	constexpr float FuryDuration = 10.f, FuryDamage = 1.4f, FuryGainDealt = 0.35f;
	bool IsHeavyStagger(LGCore::EStagger S) { return S == LGCore::EStagger::Heavy || S == LGCore::EStagger::Knockdown || S == LGCore::EStagger::Launch; }
}

ULGComboComponent::ULGComboComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

const LGCore::MoveTable& ULGComboComponent::GetTable() const
{
	return LGData::Moves();
}

void ULGComboComponent::BeginPlay()
{
	Super::BeginPlay();
	HostAdapter.Owner = this;
	Machine.Init(&LGData::Moves(), LGData::Tuning());
	Machine.SetHost(&HostAdapter);
	if (!ImpactSystem) ImpactSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_EmberImpact.NS_EmberImpact"));
	if (!ShockwaveSystem) ShockwaveSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_Shockwave.NS_Shockwave"));
	if (!SnowKickSystem) SnowKickSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_SnowKick.NS_SnowKick"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!SlashMaterial) SlashMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/M_FX_Slash.M_FX_Slash"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!ScorchMaterial) ScorchMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/MD_Scorch.MD_Scorch"));
	if (!RingMaterial) RingMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/MD_ShockRing.MD_ShockRing"));
	UE_LOG(LogLastGod, Log, TEXT("Combo: %d moves (%s)"), LGData::Moves().Num(), *LGData::Source());
}

ALGCharacter* ULGComboComponent::Arin() const
{
	return Cast<ALGCharacter>(GetOwner());
}

FVector ULGComboComponent::Feet() const
{
	const ACharacter* C = Cast<ACharacter>(GetOwner());
	const float Half = C ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
	return GetOwner()->GetActorLocation() - FVector(0, 0, Half);
}

FName ULGComboComponent::GetCurrentMoveId() const
{
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	return M ? LG::ToName(M->Id) : NAME_None;
}

bool ULGComboComponent::IsHangingInAir() const
{
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	return M && M->bAir && M->Plunge <= 0;
}

float ULGComboComponent::GetPlungeSpeed() const
{
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	if (!M || M->Plunge <= 0 || Machine.GetActive().State.bLanded || Machine.GetActive().Time < M->Startup) return 0.f;
	return static_cast<float>(M->Plunge);
}

void ULGComboComponent::SyncOwnerState()
{
	if (const ALGCharacter* A = Arin())
	{
		Machine.bGrounded = A->IsGrounded();
		Machine.bFree = A->IsFreeToAttack() && (A->HasTethers() || A->HasHatchet()); // (nothing in hand before the raid; 1.0.34: Book Two's hatchet)
		Machine.Stamina = A->GetStamina();
	}
}

void ULGComboComponent::Press(LGCore::EButton Button)
{
	SyncOwnerState();
	// Cinder Hurl: H while Hearthbreak holds its foe up (the machine's derived chain window opens only after the
	// slam, so the branch is taken here)
	if (Button == LGCore::EButton::Heavy && bSeized && !bSlammed && GrabFoe.IsValid())
		if (const LGCore::MoveSpec* Cur = Machine.CurrentMove(); Cur && Cur->Id == "GB" && Machine.GetActive().Time < Cur->Startup - 0.04 && GetTable().Find("GH"))
		{
			Machine.Interrupt();
			if (Machine.StartMove("GH", 0)) return;
		}
	// jump + L with no juggled foe within 6 m (and 4 m of height) is Kindling Dive, not the air string (a launched
	// foe can be 3 m above Arin's follow leap)
	Machine.bAirSolo = true;
	if (const ALGCharacter* A = Arin(); A && !A->IsGrounded())
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (const ALGEnemy* E : Foes->GetAlive())
				if (E->IsAirborne() && FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()) < 600.f && FMath::Abs(E->GetActorLocation().Z - A->GetActorLocation().Z) < 400.f) { Machine.bAirSolo = false; break; }
	Machine.Press(Button);
	if (ALGCharacter* A = Arin()) A->SetStamina(static_cast<float>(Machine.Stamina));
}

bool ULGComboComponent::TryCancel(LGCore::ECancel Kind)
{
	return Machine.TryCancel(Kind);
}

void ULGComboComponent::NotifyLanded()
{
	bEndingOnLanding = true;
	Machine.NotifyLanded();
	bEndingOnLanding = false;
}

void ULGComboComponent::AddFury(float Amount)
{
	if (FuryTime <= 0.f) Fury = FMath::Clamp(Fury + Amount, 0.f, FuryCap());
}

float ULGComboComponent::FuryCap() const
{
	const ULGProgressSubsystem* P = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	return P ? P->FuryMax() : 100.f;
}

void ULGComboComponent::SetLockedMoves(const TSet<FString>& Ids)
{
	Machine.Locked.clear();
	for (const FString& Id : Ids) Machine.Locked.insert(TCHAR_TO_UTF8(*Id));
}

float ULGComboComponent::DamageScaleFor(const LGCore::MoveSpec& Move) const
{
	const ULGProgressSubsystem* P = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	return P && Move.Weapon == LGCore::EWeapon::Tethers ? P->DamageScale() : 1.f;
}

LGCore::Vec3 ULGComboComponent::Reached(const LGCore::MoveSpec& Move, const LGCore::Vec3& Head) const
{
	const ULGProgressSubsystem* P = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	const double K = P && Move.Weapon == LGCore::EWeapon::Tethers ? P->ReachScale() : 1.0;
	return LGCore::Vec3{ Head.X * K, Head.Y, Head.Z * K };
}

void ULGComboComponent::BreakAlong(const FVector& A, const FVector& B, float WidthCm, const FVector& From)
{
	ULGProgressSubsystem* P = GetWorld() ? GetWorld()->GetSubsystem<ULGProgressSubsystem>() : nullptr;
	if (!P) return;
	for (const TWeakObjectPtr<ALGBreakable>& W : P->Breakables)
		if (ALGBreakable* U = W.Get())
			if (U->TestSegment(A, B, WidthCm)) U->Break(From);
}

// ---- aim: the locked foe if it is in reach, else the nearest in front. GAP 9 (spec 3.4): on the
// Simple controls the soft target the HUD's corners show (and a tap-picked foe) steer the swing and its lunge too, a step
// past the move's reach, so walking toward a foe sends the blows to him (LGCore::Wire::AimPick / AimStepM) ----
ALGEnemy* ULGComboComponent::AimTarget(const LGCore::MoveSpec& Move, float* OutStepM) const
{
	if (OutStepM) *OutStepM = 0.f;
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Foes || !A) return nullptr;
	double Reach = Move.Range;
	if (Reach <= 0) for (const LGCore::HeadSpec& H : Move.Heads) Reach = FMath::Max(Reach, H.Reach + 1.0);
	if (Reach <= 0) Reach = 3.2;
	const FVector P = A->GetActorLocation();
	const ALGEnemy* Locked = Cast<ALGEnemy>(A->GetLockTarget());
	// the soft target: the touch layer's auto-target (Simple controls only; nullptr on Classic, a desktop, a bot)
	const ALGEnemy* Soft = nullptr;
	if (LGTouch::IsSimple())
		if (const APlayerController* PC = Cast<APlayerController>(A->GetController()))
			if (const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD()))
				if (const ULGTouchWidget* T = Hud->GetTouch()) Soft = T->GetSoftTarget();
	const float Extra = LGTouch::IsSimple() ? LGCore::Wire::SoftReachExtraM : 0.f;
	TArray<ALGEnemy*> Who;
	TArray<LGCore::Wire::AimCand> C;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		const double D = FVector::Dist2D(E->GetActorLocation(), P) / 100.0, Dy = FMath::Abs(E->GetActorLocation().Z - P.Z) / 100.0;
		if (Move.bAir && !E->IsAirborne() && Dy >= 2.5) continue;
		LGCore::Wire::AimCand K;
		K.bLocked = E == Locked;
		K.bSoft = E == Soft;
		K.DistM = static_cast<float>(D);
		K.OffDeg = FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, (E->GetActorLocation() - P).Rotation().Yaw));
		K.Score = static_cast<float>(D + (Move.bAir ? Dy * 0.6 - (E->IsAirborne() ? 3.0 : 0.0) : 0.0));
		Who.Add(E);
		C.Add(K);
	}
	const int32 I = LGCore::Wire::AimPick(C.GetData(), C.Num(), static_cast<float>(Reach), Extra);
	if (I < 0) return nullptr;
	if (OutStepM && (C[I].bLocked || C[I].bSoft) && !Move.bAir)
		*OutStepM = LGCore::Wire::AimStepM(C[I].DistM, static_cast<float>(Reach), static_cast<float>(Move.Lunge), Extra);
	return Who[I];
}

// PULL's one priority list (LGCore::PullPick): the locked foe; else in a 12 m, 35-degree cone in front an open
// boss weak point, any open weak point (nearest first), a flyer; else the nearest foe within the move's reach
ALGEnemy* ULGComboComponent::PullPickR36(float RangeM, bool bAir) const
{
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Foes || !A) return nullptr;
	const FVector P = A->GetActorLocation();
	const ALGEnemy* Locked = Cast<ALGEnemy>(A->GetLockTarget());
	TArray<ALGEnemy*> Who;
	TArray<LGCore::PullPick::Candidate> C;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (E->GetFoeState() == ELGFoeState::Finished || E->IsHidden() || (bAir && !E->IsAirborne())) continue;
		const FVector D3 = E->GetActorLocation() - P;
		LGCore::PullPick::Candidate K;
		K.bLocked = E == Locked;
		K.bWeakOpen = E->HasOpenWeakPoint();
		K.bBoss = E->IsBoss();
		K.bFlyer = E->IsAirborne();
		K.DistM = static_cast<float>((bAir ? D3.Size() : D3.Size2D()) / 100.0);
		K.OffDeg = FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, D3.Rotation().Yaw));
		K.bLens = E->IsLensOpen();
		Who.Add(E);
		C.Add(K);
	}
	const int32 I = LGCore::PullPick::Choose(C.GetData(), C.Num(), RangeM);
	return I >= 0 ? Who[I] : nullptr;
}

ALGEnemy* ULGComboComponent::GetPullMarker(bool& bWeak)
{
	bWeak = false;
	const ALGCharacter* A = Arin();
	if (!ALGEnemy::R36Combat() || !A || !A->HasTethers() || Machine.Weapon != LGCore::EWeapon::Tethers) { Marker.Reset(); return nullptr; }
	const LGCore::MoveSpec* M = GetTable().Find(A->IsGrounded() ? GetTable().RootsFor(LGCore::EWeapon::Tethers).Pull : GetTable().RootsFor(LGCore::EWeapon::Tethers).AirPull);
	const float Range = M ? static_cast<float>(M->Range) : 12.f;
	MarkerAge += GetWorld()->GetDeltaSeconds();
	ALGEnemy* Cur = Marker.Get();
	const bool bValid = Cur && !Cur->IsDead() && FVector::Dist2D(Cur->GetActorLocation(), A->GetActorLocation()) < (Cur->IsLensOpen() ? LGCore::PullPick::LensRangeM : Range) * 100.f;
	// a weak point's window holds the bracket on it; otherwise it moves at most every 0.2 s (no flicker between two foes),
	// and a lens that starts to glow takes the bracket at once
	bool bLensNow = false;
	if (!(bValid && Cur->IsLensOpen()))
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (const ALGEnemy* E : Foes->GetAlive()) if (E && E->IsLensOpen()) { bLensNow = true; break; }
	if (!(bValid && Cur->HasOpenWeakPoint()) && (MarkerAge >= 0.2f || !bValid || bLensNow))
	{
		Marker = PullPickR36(Range, !A->IsGrounded());
		MarkerAge = 0.f;
	}
	Cur = Marker.Get();
	bWeak = Cur && Cur->HasOpenWeakPoint();
	return Cur;
}

ALGEnemy* ULGComboComponent::PullTarget(float RangeM, bool bAir) const
{
	// the bracket's foe is the one PULL takes, so the target cannot change between the look and the press
	if (ALGEnemy::R36Combat())
	{
		if (ALGEnemy* M = Marker.Get(); M && !M->IsDead() && Arin() && FVector::Dist2D(M->GetActorLocation(), Arin()->GetActorLocation()) < (M->IsLensOpen() ? LGCore::PullPick::LensRangeM : RangeM) * 100.f && (!bAir || M->IsAirborne())) return M;
		return PullPickR36(RangeM, bAir);
	}
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Foes || !A) return nullptr;
	const FVector P = A->GetActorLocation();
	ALGEnemy* Locked = Cast<ALGEnemy>(A->GetLockTarget());
	ALGEnemy *Front = nullptr, *Any = nullptr;
	double FrontD = 1e9, AnyD = 1e9;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (E->GetFoeState() == ELGFoeState::Finished || (bAir && !E->IsAirborne())) continue;
		const FVector D3 = E->GetActorLocation() - P;
		const double Range = (bAir ? D3.Size() : D3.Size2D()) / 100.0;
		if (Range >= RangeM) continue;
		if (E == Locked) return E;
		const double D = D3.Size2D();
		if (D < AnyD) { AnyD = D; Any = E; }
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, D3.Rotation().Yaw)) < FMath::RadiansToDegrees(0.9f) && D < FrontD) { FrontD = D; Front = E; }
	}
	return Front ? Front : Any;
}

bool ULGComboComponent::TetherPull()
{
	ALGCharacter* A = Arin();
	if (!A || !A->HasTethers() || Machine.Weapon != LGCore::EWeapon::Tethers || !A->IsFreeToAttack()) return false;
	// (a glowing lens's PULL cuts any blow short: the window is 0.8 s and a player mid-combo pressed it and nothing
	// happened)
	const bool bLensCall = Marker.IsValid() && Marker->IsLensOpen();
	if (!bLensCall && Machine.IsAttacking() && !LGCore::CanCancel(*Machine.CurrentMove(), Machine.GetActive().Time, LGCore::ECancel::Dodge)) return false;
	const bool bGround = A->IsGrounded();
	if (bLensCall && !bGround) UE_LOG(LogLastGod, Log, TEXT("Wickeye PULL: Arin is not grounded (the air pull)"));
	std::string Id = bGround ? GetTable().RootsFor(LGCore::EWeapon::Tethers).Pull : GetTable().RootsFor(LGCore::EWeapon::Tethers).AirPull;
	// once Mardun's link has woken, the grounded pull is Undertow (heavier: tears shields, hauls the heavy)
	if (bGround && GetTable().Find("UT"))
		if (const ULGSaveSubsystem* Save = A->GetGameInstance() ? A->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr; Save && Save->bUndertow) Id = "UT";
	const LGCore::MoveSpec* M = GetTable().Find(Id);
	ALGEnemy* Target = M ? PullTarget(static_cast<float>(M->Range), !bGround) : nullptr;
	if (bLensCall && !Target) UE_LOG(LogLastGod, Log, TEXT("Wickeye PULL refused: no target for %hs (move %d, ground %d)"), Id.c_str(), M ? 1 : 0, bGround ? 1 : 0);
	if (!Target) return false;
	Machine.Interrupt();
	A->SetActorRotation(FRotator(0.f, (Target->GetActorLocation() - A->GetActorLocation()).Rotation().Yaw, 0.f));
	Machine.bGrounded = bGround;
	Machine.bFree = true;
	Machine.Stamina = A->GetStamina();
	const bool bStarted = Machine.StartMove(Id, 0);
	if (bLensCall && !bStarted)
		UE_LOG(LogLastGod, Log, TEXT("Wickeye PULL refused: %hs did not start (locked %d, weapon %d/%d, air %d ground %d, stamina %.0f cost %.0f)"), Id.c_str(), Machine.IsLocked(Id) ? 1 : 0,
			M ? static_cast<int32>(M->Weapon) : -1, static_cast<int32>(Machine.Weapon), M && M->bAir ? 1 : 0, bGround ? 1 : 0, static_cast<float>(Machine.Stamina), M ? static_cast<float>(M->Cost) : 0.f);
	A->SetStamina(static_cast<float>(Machine.Stamina));
	if (bStarted) ++PullsStarted;
	if (bStarted && A->GetTethers()) A->GetTethers()->HookLine(1, Target, static_cast<float>(M->Startup + M->Active));
	// the bracketed lens is what PULL takes, at any range the bracket shows (the chain's sweep reaches 6 m, a
	// Wickeye draws from 8-14 m): the sight is freed as the chain flies, so the marker's promise always holds
	if (bStarted && Target->IsLensOpen())
	{
		++PullsLanded;
		LGTouch::Buzz(this, 28, 0.55f);
		Target->OnTetherHooked(A);
	}
	return bStarted;
}

bool ULGComboComponent::ActivateFury()
{
	ALGCharacter* A = Arin();
	if (!A || Fury < 100.f || FuryTime > 0.f) return false;
	Machine.Interrupt();
	// rage segments lengthen the bar; it drains 10 a second, so a fuller bar burns longer
	FuryTime = FuryDuration * Fury / 100.f;
	UE_LOG(LogLastGod, Log, TEXT("FuryOn: %.1f s of fire at frame %llu (game %.2f s)"), FuryTime, (unsigned long long)GFrameCounter, GetWorld()->GetTimeSeconds());
	A->FuryRoar(0.5f);
	// the burst: radius 4 m, 12 damage, a 2.5 m shove, everything around
	LGCore::AreaSpec Burst;
	Burst.At = 0;
	Burst.Radius = 4;
	Burst.Damage = 12;
	Burst.Push = 2.5;
	Burst.Stagger = LGCore::EStagger::Stagger;
	LGCore::MoveSpec Roar;
	Roar.Id = "fury";
	Roar.HitStop = 0.1;
	Yaw0 = A->GetActorRotation().Yaw;
	HandleArea(Roar, Burst);
	// the Fury's own burst and a burning aura on Arin while it lasts (Data/FX.json "fury", "furyAura")
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
	{
		if (!LGFlames::On()) FX->Spawn(TEXT("fury"), Feet(), FRotator(0.f, Yaw0, 0.f), 1.f); // (the ring of fire has its own sparks, HandleAreaAt)
		for (UNiagaraComponent* N : FuryAura) if (IsValid(N)) N->Deactivate();
		// (no flame aura: its fire flipbooks rode Arin's fists and wrists through every Fury fight; the brands'
		// edges burn at 1.6 heat instead)
		if (!LGUE3::R7On()) FuryAura = FX->SpawnAttached(TEXT("furyAura"), A->GetMesh(), TEXT("spine_03"));
	}
	if (ULGCameraRig* Rig = A->GetCameraRig())
	{
		Rig->AddTrauma(0.6f);
		Rig->FovKick(5.f); // a visible pulse (3 read as nothing on a phone)
	}
	// (nobody can tell what FURY does): a glow on Arin while it burns, a red flash at the screen's edge and
	// one line saying what it does, with the real numbers (1.4x damage, 0.7x damage taken, seconds from the bar)
	if (FuryGlow.IsValid()) FuryGlow->End();
	FuryGlow = ALGFuryAura::Spawn(A, FuryTime);
	if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		Prog->Flash[4] = 1.f;
		Prog->Toast(UTF8_TO_TCHAR(LGCore::Wire::FuryToast(FuryTime).c_str()), FLinearColor(1.f, 0.55f, 0.18f), 4.f);
	}
	UseCounts.FindOrAdd(TEXT("fury"))++;
	// Ash Fury lit, its fire while it burns, and its end
	LGAudio::Cause(A, TEXT("arin.fury"), A->GetActorLocation());
	LGAudio::Event(this, TEXT("fury.ignite"), A->GetActorLocation(), 1.f);
	if (!FuryLoop) FuryLoop = LGAudio::EventLoop(this, TEXT("fury.loop"), A->GetRootComponent(), 1.f);
	return true;
}

// ---- the machine's callbacks ----
void ULGComboComponent::HandleMoveStarted(const LGCore::MoveSpec& Move, double Keep)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	HitKeys.Reset();
	bHooked = false;
	AimStep = 0.f;
	if (Keep == 0)
		if (const ALGEnemy* E = AimTarget(Move, &AimStep))
			A->SetActorRotation(FRotator(0.f, (E->GetActorLocation() - A->GetActorLocation()).Rotation().Yaw, 0.f));
	Yaw0 = A->GetActorRotation().Yaw;
	A->HaltForMove(Move.bAir);
	const FName Id = LG::ToName(Move.Id);
	UseCounts.FindOrAdd(UTF8_TO_TCHAR(Move.Id.c_str()))++;
	// the gear moves on the press; the swing itself is heard when the weapon moves (TickSwing, at the move's
	// first active frame), not here
	LGAudio::Event(this, TEXT("gear"), A->GetActorLocation(), 1.f, UTF8_TO_TCHAR(Move.Id.c_str()));
	LGAudio::Cause(A, TEXT("move.press"), A->GetActorLocation(), UTF8_TO_TCHAR(Move.Id.c_str()));
	bSwung = false;
	LGAudio::StopLoop(SpinLoop, 0.1f);
	// the placeholder clip is stretched over the move's whole length, so its strike lands near the contact
	const double Length = Move.bLoop ? Move.Startup + Move.Active : Move.Plunge > 0 ? Move.Startup + 0.6 + Move.Recovery : Move.Total;
	LGAnim::Play(A, Id, static_cast<float>(Length), static_cast<float>(Keep));
	BeginV07(Move);
	OnMoveStarted.Broadcast(Id);
}

void ULGComboComponent::HandleMoveEnded(const LGCore::MoveSpec& Move, bool bInterrupted)
{
	LGAudio::StopLoop(SpinLoop, 0.15f);
	ALGCharacter* A = Arin();
	if (!A) return;
	// release AIR-10: a spin cut short by a landing keeps its facing instead of snapping back (a chain or a cancel still
	// restores it, so the next move strikes where the string was aimed)
	if (Move.HasSpin() && !bEndingOnLanding) A->SetActorRotation(FRotator(0.f, Yaw0, 0.f));
	if (bInterrupted || LGAnim::HasWarp(LG::ToName(Move.Id))) LGAnim::Stop(A, LG::ToName(Move.Id), bInterrupted ? 0.12f : 0.18f);
	EndV07(Move, bInterrupted);
}

void ULGComboComponent::HandleSweep(const LGCore::MoveSpec& Move, int HeadIndex, int Pass, const LGCore::Vec3& Head)
{
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return;
	// the chain is a segment from the hand (1.2 m up) to the brand head (spec section 6)
	const FVector Base = Feet();
	const FVector A3 = Base + FVector(0, 0, 120.f), B3 = LG::MoveToWorld(Reached(Move, Head), Base, Yaw0);
	const auto ToCore = [](const FVector& V) { return LGCore::Vec3{ V.X / 100.0, V.Z / 100.0, V.Y / 100.0 }; };
	// Starfall strikes "through the fall" (spec section 5): while Arin plunges, the falling ember streak under each brand
	// (from the held head down past the feet) sweeps too, so a juggled foe below the brands is struck on the way down
	const bool bStreak = Move.Plunge > 0 && !Machine.GetActive().State.bLanded && Machine.GetActive().Time >= Move.Startup;
	const FVector C3 = FVector(B3.X, B3.Y, Base.Z - 30.f);
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (E->GetFoeState() == ELGFoeState::Finished) continue;
		const uint64 Key = (static_cast<uint64>(E->GetFoeId()) << 32) | static_cast<uint32>(Pass + 1000);
		if (HitKeys.Contains(Key)) continue;
		const FVector At = E->GetActorLocation();
		const double FeetZ = E->GetFeetZ() / 100.0;
		const auto Test = [&](const FVector& From, const FVector& To, LGCore::SegmentHit& Out)
		{
			Out = LGCore::SegmentDistance(At.X / 100.0, At.Y / 100.0, ToCore(From), ToCore(To));
			if (Out.D > Move.Width + E->GetBodyRadius()) return false;
			// a vertical streak: the closest point is at the foe's own height, clamped to the streak
			if (From.X == To.X && From.Y == To.Y) Out.Point.Y = FMath::Clamp(FeetZ + 1.0, To.Z / 100.0, From.Z / 100.0);
			return Out.Point.Y >= FeetZ - 0.3 && Out.Point.Y <= FeetZ + E->GetBodyHeight() + 0.2;
		};
		LGCore::SegmentHit Hit;
		// release AIR-04: an air light also reaches down from its head to below Arin's feet against a standing foe (the
		// hand-to-head segment alone passed over a raider's head from ~1.5 m up)
		const bool bReachDown = Move.bAir && Move.Plunge <= 0 && !E->IsAirborne();
		const FVector Low(B3.X, B3.Y, Base.Z - 120.f);
		if (!Test(A3, B3, Hit) && !(bStreak && Test(B3, C3, Hit)) && !(bReachDown && (Test(B3, Low, Hit) || Test(A3, Low, Hit)))) continue;
		HitKeys.Add(Key);
		Strike(E, Move, FVector(Hit.Point.X, Hit.Point.Z, Hit.Point.Y) * 100.0);
	}
	BreakAlong(A3, B3, static_cast<float>(Move.Width) * 100.f, A3);
	(void)HeadIndex;
}

void ULGComboComponent::Strike(ALGEnemy* Enemy, const LGCore::MoveSpec& Move, const FVector& Contact)
{
	ALGCharacter* A = Arin();
	Machine.NotifyConnected();
	bool bHauled = false;
	// (Searing Drag hauls every foe it strikes, not only the first, and leaves each open to a grab for 0.8 s)
	if (Move.Hook != LGCore::EHook::None && (!bHooked || Move.Id == "DR")) bHauled = Hook(Enemy, Move);
	if (Move.Id == "DR" && !Enemy->IsBigFoe()) Enemy->SetOpen(0.8f);
	const bool bHeavy = IsHeavyStagger(Move.Stagger);
	FLGHit Hit;
	// the legacy string's contacts each carry their own damage
	double Damage = Move.Damage;
	if (Move.bLegacy && !Move.ContactDamage.empty())
	{
		size_t C = 0;
		while (C + 1 < Move.ContactTimes.size() && Machine.GetActive().Time > Move.ContactTimes[C] + 0.06) ++C;
		Damage = Move.ContactDamage[FMath::Min(C, Move.ContactDamage.size() - 1)];
	}
	Hit.Damage = FMath::RoundToFloat(static_cast<float>(Damage) * (FuryTime > 0.f ? FuryDamage : 1.f) * DamageScaleFor(Move));
	Hit.Stagger = LG::ToStagger(Move.Stagger);
	Hit.Push = static_cast<float>(Move.Push);
	Hit.Launch = static_cast<float>(Move.Launch);
	Hit.Lift = static_cast<float>(Move.Lift);
	Hit.HitStop = static_cast<float>(Move.HitStop);
	Hit.Source = Move.Weapon == LGCore::EWeapon::Sword ? (bHeavy ? ELGSource::Heavy : ELGSource::Sword) : (bHeavy ? ELGSource::Heavy : ELGSource::Chain);
	Hit.bAir = Move.bAir;
	Hit.bBreakPoise = bHeavy;
	Hit.MoveId = LG::ToName(Move.Id);
	Hit.From = A ? A->GetActorLocation() : Contact;
	Hit.Contact = Contact;
	// the camera nudge already says which way each move swings (L1 sweeps right to left: -0.5)
	Hit.Side = FMath::Clamp(static_cast<float>(Move.NudgeSide) * 2.f, -1.f, 1.f);
	const float Before = Enemy->GetHealthFraction();
	// the blow is the foe's material (heavier for a heavy blow on flesh), the weapon's own layer (the burning
	// brand or the blade) and, when it kills, the kill's sweetener; a hook biting adds its bite
	const FName Material = Enemy->HitMaterial(Hit);
	const float Stop = Enemy->ReceiveHit(Hit);
	// a guarded or dodged blow (ALGEnemy::TryDefend) has no contact: no flesh sound, slash, hit-stop or buzz
	if (Enemy->WasDefended()) { Record(Move, Hit, 0.f); return; }
	Record(Move, Hit, Before > 0.f ? Hit.Damage : 0.f);
	{
		const FString Detail = FString::Printf(TEXT("%s %s %s"), *Material.ToString(), bHeavy ? TEXT("heavy") : TEXT("light"), UTF8_TO_TCHAR(Move.Id.c_str()));
		LGAudio::Cause(A, TEXT("move.contact"), Contact, Detail);
		const FName Body = Material == TEXT("flesh") && bHeavy ? FName(TEXT("hit.flesh_heavy")) : FName(*(TEXT("hit.") + Material.ToString()));
		// louder light blows, and under a heavy blow on armour, ice or wood a body thud (the clang alone read light)
		LGAudio::Event(this, Body, Contact, bHeavy ? 1.f : 0.95f, Detail);
		LGAudio::Event(this, Move.Weapon == LGCore::EWeapon::Sword ? TEXT("hit.weapon_sword") : TEXT("hit.weapon_chain"), Contact, bHeavy ? 1.f : 0.9f, Detail);
		if (bHeavy && Material != TEXT("flesh")) LGAudio::Event(this, TEXT("hit.flesh_heavy"), Contact, 0.55f, Detail);
		if (Before > 0.f && Enemy->IsDead())
		{
			const bool bFinisher = Enemy->GetFoeState() == ELGFoeState::Finished || Enemy->IsBoss();
			LGAudio::Cause(A, TEXT("move.kill"), Contact, bFinisher ? TEXT("finisher") : TEXT("kill"));
			LGAudio::Event(this, bFinisher ? TEXT("finisher") : TEXT("kill"), Contact, 1.f, Detail);
		}
	}
	// a hauled foe is held reeling while it is dragged in
	if (bHauled && !Enemy->IsDead() && !Enemy->IsAirborne()) Enemy->HoldStagger(0.95f);
	// air contacts keep Arin hanging
	// (release AIR-02: 2 m/s, was 1.2: the hang no longer starts at the bottom of the rise, so a string kept landing short)
	if (A && Move.bAir && !A->IsGrounded()) A->LiftAtLeast(2.f);
	AfterHit(Enemy, Hit.Damage * (Before > 0.f ? 1.f : 0.f), Stop, bHeavy ? 0.6f : 0.3f, &Move);
	// the crescent where the chain met the body (loop 18: at the foe's chest it "floated well away from the chain")
	SpawnSlash(Contact, &Move, bHeavy ? 0.6f : 0.3f);
	// v12: a brand's strike throws a burst of sparks
	if (Move.Weapon == LGCore::EWeapon::Tethers && A)
		if (ULGTetherComponent* T = A->GetTethers()) T->BrandHit(Contact);
}

void ULGComboComponent::AfterHit(ALGEnemy* Enemy, float Dealt, float HitStop, float Weight, const LGCore::MoveSpec* Move)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	// (players:  "hits feel light"): on a phone the stop holds a few whole frames (light 2, heavy 3,
	// a kill 4 at 30 fps; the Cyclone's per-tick stops under 0.04 s keep their single frame), the lens shakes harder and
	// the hand feels it, strongest on heavy blows and finishers
	const bool bPhoneFeel = LGTouch::IsOn();
	const LGCore::HitFeel Feel = LGCore::PhoneHit(HitStop, Weight, Enemy && Enemy->IsDead());
	if (bPhoneFeel) HitStop = Feel.HitStop;
	if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(A, Enemy, HitStop);
	LGTouch::Buzz(this, Feel.BuzzMs, Feel.BuzzStrength);
	if (bPhoneFeel)
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(Feel.Trauma);
	if (ULGCameraRig* Rig = A->GetCameraRig())
	{
		Rig->Impact(Weight, Move ? static_cast<float>(Move->NudgeSide) : 0.f, Move ? static_cast<float>(Move->NudgeUp) : -0.3f, Move ? static_cast<float>(Move->NudgeIn) : 0.f);
		// and the lens punches in a few degrees on contact, easing back over ~0.3 s
		// loop 17: harder (was 1.5 + 4 w, no shake): "the camera stays locked with no shake or punch-in"
		Rig->FovKick(-(3.f + Weight * 7.f));
		Rig->AddTrauma(0.12f + Weight * 0.3f);
	}
	AddFury(Dealt * FuryGainDealt);
	const int32 Count = Counter.Hit(GetWorld()->GetTimeSeconds());
	OnComboHit.Broadcast(Count);
	// sparks thrown along the blow (the system's cone points down its X); v0.3 loop 3: sized by the blow's weight
	// (loops 1-2: the sparks too small)
	// (not with lg.R6: its flame puffs read as a fireball where the brand strikes; the brand's own 20-spark burst
	// and the hit's sparks carry the contact)
	if (ImpactSystem && Enemy && !LGUE3::R6On())
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactSystem, Enemy->GetActorLocation() + FVector(0, 0, 40.f), (Enemy->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D().Rotation(), FVector((1.2f + Weight * 1.6f) * (FuryTime > 0.f ? 1.3f : 1.f)), true, true, LGImpactPool());
	// a grounded hit scorches the snow at the foe's feet too (loops 32-37: "no ground interaction")
	// (the char only: on light hits the bright ring read as a debug target marker, loop 39)
	// (loop 29: heavy blows only, and gone in a few seconds: every blow's char lingered 8 s as "brown smear decals on
	// the snow", loop 28)
	// (never on a brand's hit or landing: spec v2 11, the hit is its sparks and one 0.08 s light)
	const bool bR9Brand = LGUE3::R9On() && Move && Move->Weapon == LGCore::EWeapon::Tethers;
	if (Enemy && !Enemy->IsAirborne() && Weight >= 0.5f && !bR9Brand) Scorch(Enemy->GetActorLocation() - FVector(0, 0, 80.f), 34.f + Weight * 30.f, false);
	// loop 9: the blow lights the foe and the snow round it for an instant (loop 8: "no light emission")
	// (loop 11: low at the contact's ground and dimmer: at chest height it washed the whole foe orange, "a debug highlight")
	// (blade spec v2 11: a brand's hit has one light of its own, ULGTetherComponent::BrandHit; no flashes here)
	const bool bBrandHit = LGUE3::R8On() && Move && Move->Weapon == LGCore::EWeapon::Tethers;
	if (Enemy && !bBrandHit) SpawnFlash(Enemy->GetActorLocation() - FVector(0, 0, 55.f) + (A->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D() * 90.f, Weight * 0.6f);
	// and a second, smaller one between the two at head height, so the blow lights Arin's face and arms too (the
	// audit: "no light flash reaches the environment on a hit")
	if (Enemy && !bBrandHit) SpawnFlash(FMath::Lerp(Enemy->GetActorLocation(), A->GetActorLocation(), 0.55f) + FVector(0, 0, 70.f), Weight * 0.35f);
	// and kicks snow up round its boots, thrown along the blow (loop 1: "no debris, no snow kick-up")
	// (not on a brand's hit: its snow kick read as a white puff by the foe in the side captures; spec v2 11)
	if (SnowKickSystem && Enemy && !Enemy->IsAirborne() && !bR9Brand)
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ULGFXSubsystem::GroundOf(this, SnowKickSystem), Enemy->GetActorLocation() - FVector(0, 0, 85.f), (Enemy->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D().Rotation(), FVector(0.7f + Weight), true, true, LGImpactPool());
	// while Ash Fury burns every blow throws a flash and a short flame of its own (spheres, not Niagara: LowEnd cuts
	// those), so the stronger hit reads on every tier
	if (Enemy && FuryTime > 0.f) ALGBurnFlame::Spawn(GetWorld(), Enemy->GetActorLocation() + FVector(0, 0, 60.f), 0.55f + 0.5f * Weight, 0.45f, Enemy->GetMesh());
	// the layered effects of Data/FX.json ("hit" on every blow, "heavy" gated by weight there)
	if (Enemy && !bR9Brand)
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			const FRotator Along = (Enemy->GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D().Rotation();
			FX->Spawn(TEXT("hit"), Enemy->GetActorLocation() + FVector(0, 0, 40.f), Along, Weight + (FuryTime > 0.f ? 0.25f : 0.f), FuryTime > 0.f ? 1.6f : 1.f);
			if (!Enemy->IsAirborne()) FX->Spawn(TEXT("hitGround"), Enemy->GetActorLocation() - FVector(0, 0, 85.f), Along, Weight);
		}
}

// Tether Pull, Brand Lance and Skyhook: haul the foe in, or zip Arin to it (Veyr, a reeling, downed or airborne foe).
bool ULGComboComponent::QAStrike(ALGEnemy* Enemy, const FString& MoveId, bool bFirstContact)
{
	const LGCore::MoveSpec* Move = Enemy ? GetTable().Find(TCHAR_TO_UTF8(*MoveId)) : nullptr;
	if (!Move) return false;
	if (bFirstContact) bHooked = false;
	if (const ALGCharacter* A = Arin()) Yaw0 = static_cast<float>(A->GetActorRotation().Yaw);
	Strike(Enemy, *Move, Enemy->GetActorLocation() + FVector(0, 0, 100.f));
	return true;
}

bool ULGComboComponent::Hook(ALGEnemy* Enemy, const LGCore::MoveSpec& Move)
{
	ALGCharacter* A = Arin();
	if (!A) return false;
	bHooked = true;
	++PullsLanded;
	// the chain biting is felt in the hand
	LGTouch::Buzz(this, 28, 0.55f);
	// a boss's weak point, a shield or a lantern takes the hook its own way (LGFoes.cpp)
	if (Enemy->OnTetherHooked(A)) return true;
	LGAudio::Cause(A, TEXT("move.hook"), Enemy->GetActorLocation(), UTF8_TO_TCHAR(Move.Id.c_str()));
	LGAudio::Event(this, TEXT("hook_bite"), Enemy->GetActorLocation(), 1.f, UTF8_TO_TCHAR(Move.Id.c_str()));
	const ELGFoeState S = Enemy->GetFoeState();
	// Part 2, the Galehook: the chain hooks the wind too, so a foe more than 7 m off is a road to it (Arin
	// rides the chain out instead of hauling the foe in), and a zip onto a flying foe carries him up with it
	const ULGSaveSubsystem* Saves = A->GetGameInstance() ? A->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const bool bGale = Saves && Saves->bGalehook && FVector::Dist2D(A->GetActorLocation(), Enemy->GetActorLocation()) > 700.f;
	const bool bZip = bGale || Move.Hook == LGCore::EHook::Zip || Enemy->IsBoss() ||
		(Move.Hook == LGCore::EHook::Auto && (Enemy->IsAirborne() || S == ELGFoeState::Stagger || S == ELGFoeState::Down || S == ELGFoeState::Getup));
	const FVector P = A->GetActorLocation(), E = Enemy->GetActorLocation();
	if (bZip)
	{
		const float Gap = Enemy->IsAirborne() ? 140.f : Enemy->IsBoss() ? 230.f : 180.f;
		FVector To = E + (P - E).GetSafeNormal2D() * Gap;
		To.Z = Enemy->IsAirborne() ? E.Z : P.Z;
		A->Zip(To, Enemy->IsAirborne(), bGale ? 0.34f : 0.24f);
		if (bGale)
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), P, FRotator::ZeroRotator, 0.5f, 0.7f);
		LGAudio::Event(this, TEXT("zip"), P, 1.f, UTF8_TO_TCHAR(Move.Id.c_str()));
		A->SetImmune(0.3f);
		Machine.ResetAirLights();
	}
	else if (ULGTetherComponent* T = A->GetTethers())
	{
		const FVector Fwd = FRotator(0.f, Yaw0, 0.f).Vector();
		T->Yank(Enemy, FVector(P.X, P.Y, E.Z) + Fwd * 180.f, 0.26f);
	}
	return !bZip;
}

void ULGComboComponent::HandleCrack(const LGCore::MoveSpec& Move, const LGCore::Vec3& Head)
{
	const FVector At = LG::MoveToWorld(Head, Feet(), Yaw0);
	// (blade spec v2, 11): a slam's brand striking the ground kicks snow and grit, with no light and no flash (the
	// orange shock ring and the sparks' glow read as a fire flash under the brand)
	if (LGUE3::R8On() && Move.Weapon == LGCore::EWeapon::Tethers)
	{
		if (SnowKickSystem) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ULGFXSubsystem::GroundOf(this, SnowKickSystem), At, FRotator(0.f, Yaw0, 0.f), FVector(1.2f), true, true, LGImpactPool());
		if (!LGUE3::R9On()) Scorch(At, 70.f, false);
		if (ALGCharacter* A = Arin())
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.35f);
		return;
	}
	if (ShockwaveSystem) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ShockwaveSystem, At, FRotator::ZeroRotator, FVector(0.5f), true, true, LGImpactPool());
	Scorch(At, 70.f);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), At, FRotator(0.f, Yaw0, 0.f), 0.5f);
	if (ALGCharacter* A = Arin())
		if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.35f);
	(void)Move;
}

// A shockwave (Kiln Breaker, Starfall, the Fury burst): every foe on the ground within the radius.
void ULGComboComponent::HandleArea(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area)
{
	HandleAreaAt(Move, Area, Feet() + FRotator(0.f, Yaw0, 0.f).Vector() * static_cast<float>(Area.Forward * 100.0));
}

// (at any point: Rift Brand's line of bursts, Pyreshard's lodged brand)
void ULGComboComponent::HandleAreaAt(const LGCore::MoveSpec& Move, const LGCore::AreaSpec& Area, const FVector& Center)
{
	ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	ALGCharacter* A = Arin();
	if (!Foes || !A) return;
	// (lg.Fire): Fury begins with a ring of our own tongues that runs out along the ground; the slam's blast of rubble and its
	// glow stood before Arin as a grey cloud with yellow blobs for half a second
	const bool bRing = Move.Id == "fury" && LGSurge::FuryRing(A, Center, static_cast<float>(Area.Radius) * 100.f);
	if (ShockwaveSystem && !bRing) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ShockwaveSystem, Center, FRotator::ZeroRotator, FVector(static_cast<float>(Area.Radius / 3.5)), true, true, LGImpactPool());
	Scorch(Center, static_cast<float>(Area.Radius) * 45.f);
	if (ULGFXSubsystem* FX = bRing ? nullptr : GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), Center, FRotator(0.f, Yaw0, 0.f), 1.f, static_cast<float>(Area.Radius / 3.5));
	// loop 10: a shockwave lands harder than any single blow (loop 9: "the heavy slam reads about as strong as a light
	// attack"): a wide light burst at the ground and a big crescent over the point of impact
	// (loop 24: no crescent of its own: stacked on the sweeps' crescents it read as "a clip-art sigil with lightning")
	SpawnFlash(Center + FVector(0, 0, 60.f), 1.6f);
	// a shockwave shatters every urn in its ring
	BreakAlong(Center, Center + FVector(0, 0, 60.f), static_cast<float>(Area.Radius) * 100.f, Center);
	// (the Fury's burst is heard as fury.ignite, from ActivateFury)
	if (Move.Id != "fury")
	{
		LGAudio::Cause(A, TEXT("move.shockwave"), Center, UTF8_TO_TCHAR(Move.Id.c_str()));
		LGAudio::Event(this, TEXT("slam"), Center, 1.f, UTF8_TO_TCHAR(Move.Id.c_str()));
	}
	if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.55f);
	const bool bFury = Move.Id == "fury";
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (E->GetFoeState() == ELGFoeState::Finished || E->GetFoeState() == ELGFoeState::Held) continue;
		const FVector At = E->GetActorLocation();
		if (FVector::Dist2D(At, Center) / 100.0 > Area.Radius + E->GetBodyRadius() || (At.Z - E->GetSimpleCollisionHalfHeight() - Center.Z) / 100.0 > 1.2) continue;
		FLGHit Hit;
		Hit.Damage = FMath::RoundToFloat(static_cast<float>(Area.Damage) * (FuryTime > 0.f && !bFury ? FuryDamage : 1.f) * DamageScaleFor(Move));
		Hit.Stagger = LG::ToStagger(Area.Stagger);
		Hit.Push = static_cast<float>(Area.Push);
		if (Move.Id == "ER") Hit.Launch = 7.f; // Rift Brand throws small foes up 7 m/s (a juggle opener)
		Hit.HitStop = Move.HitStop > 0 ? static_cast<float>(Move.HitStop) : 0.1f;
		Hit.Source = bFury ? ELGSource::Fire : ELGSource::Heavy;
		Hit.bBreakPoise = true;
		Hit.MoveId = LG::ToName(Move.Id);
		Hit.From = Center;
		Hit.Contact = At;
		const float Before = E->GetHealthFraction();
		const float Stop = E->ReceiveHit(Hit);
		Record(Move, Hit, Before > 0.f ? Hit.Damage : 0.f);
		AfterHit(E, Hit.Damage * (Before > 0.f ? 1.f : 0.f), Stop, 0.6f, &Move);
	}
}

void ULGComboComponent::HandleFollowLeap(const LGCore::MoveSpec& Move)
{
	if (ALGCharacter* A = Arin()) A->Leap(9.6f);
	(void)Move;
}

void ULGComboComponent::HandleTired(const LGCore::MoveSpec& Move)
{
	UE_LOG(LogLastGod, Verbose, TEXT("Too tired for %s"), UTF8_TO_TCHAR(Move.Id.c_str()));
}

FString ULGComboComponent::DescribeForQA() const
{
	const std::string& Root = GetTable().RootMove(LGCore::EButton::Light, Machine.Weapon, !Machine.bGrounded);
	const LGCore::MoveSpec* R = GetTable().Find(Root);
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	return FString::Printf(TEXT("grounded %d free %d weapon %d move %s t %.2f | root L %s found %d air %d legacy %d weapon %d | airLights %d stamina %.0f"),
		Machine.bGrounded, Machine.bFree, static_cast<int32>(Machine.Weapon), M ? UTF8_TO_TCHAR(M->Id.c_str()) : TEXT("-"), Machine.GetActive().Time,
		UTF8_TO_TCHAR(Root.c_str()), R != nullptr, R ? R->bAir : -1, R ? R->bLegacy : -1, R ? static_cast<int32>(R->Weapon) : -1, Machine.AirLightsUsed(), Machine.Stamina);
}

void ULGComboComponent::Record(const LGCore::MoveSpec& Move, const FLGHit& Hit, float Dealt)
{
	static const TCHAR* Names[] = { TEXT("flinch"), TEXT("stagger"), TEXT("heavy"), TEXT("knockdown"), TEXT("launch") };
	FLGMoveStat& S = Stats.FindOrAdd(UTF8_TO_TCHAR(Move.Id.c_str()));
	++S.Hits;
	S.Damage += Dealt;
	if (S.FirstContact < 0.f) S.FirstContact = Machine.CurrentMove() == &Move ? static_cast<float>(Machine.GetActive().Time) : 0.f;
	S.Reactions.Add(Names[FMath::Clamp(static_cast<int32>(Hit.Stagger), 0, 4)]);
}

// A charred patch with a dying ember rim where a slam or a shockwave struck the snow (fades over a few seconds).
void ULGComboComponent::Scorch(const FVector& At, float RadiusCm, bool bRing)
{
	if (!ScorchMaterial) return;
	FHitResult Ground;
	FVector Where = At;
	if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0, 0, 150.f), At - FVector(0, 0, 400.f), ECC_Visibility)) Where = Ground.ImpactPoint;
	if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(this, ScorchMaterial, FVector(80.f, RadiusCm, RadiusCm), Where, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), 9.f))
		D->SetFadeOut(1.0f, 2.5f, true);
	// the shock ring runs out over the snow as its decal fades (MD_ShockRing reads the fade as time)
	if (RingMaterial && bRing)
		if (UDecalComponent* R = UGameplayStatics::SpawnDecalAtLocation(this, RingMaterial, FVector(90.f, RadiusCm * 2.4f, RadiusCm * 2.4f), Where, FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f), 0.5f))
			R->SetFadeOut(0.f, 0.42f, true);
}

// ---- per frame ----
void ULGComboComponent::SpawnSlash(const FVector& At, const LGCore::MoveSpec* Move, float Weight)
{
	// no crescent: an orange arc ribbon round each blow read as a flame swoosh (L1, H1, the Cyclone); the brand's
	// edge band and its sparks carry the blow
	if (LGUE3::R7On()) return;
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Cam || !SlashMaterial || !Plane || !GetOwner()) return;
	// one crescent per blow: a heavy's quick successive contacts stacked them into "lightning ribbons" (loop 24)
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now - LastSlashAt < 0.15) return;
	LastSlashAt = Now;
	// the quad faces the lens; its +U (the crescent's bulge) starts screen-up and is rolled to the swing: overhead slams
	// arc over the top, launchers under, side lashes cut diagonally the way they swing
	const FVector ToCam = (Cam->GetCameraLocation() - At).GetSafeNormal();
	const FQuat Face = FRotationMatrix::MakeFromZX(ToCam, FVector::UpVector).ToQuat();
	float Roll = Move && Move->NudgeSide > 0.0 ? -62.f : 62.f;
	if (Move && (Move->Stagger == LGCore::EStagger::Knockdown || Move->Stagger == LGCore::EStagger::Heavy)) Roll = FMath::FRandRange(-15.f, 15.f);
	if (Move && Move->Stagger == LGCore::EStagger::Launch) Roll = 180.f + FMath::FRandRange(-20.f, 20.f);
	Roll += FMath::FRandRange(-12.f, 12.f);
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
	C->SetStaticMesh(Plane);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bAffectDistanceFieldLighting = false;
	C->SetReceivesDecals(false);
	C->SetupAttachment(GetOwner()->GetRootComponent());
	C->RegisterComponent();
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(SlashMaterial, C);
	Mid->SetScalarParameterValue(TEXT("Progress"), 0.f);
	if (FuryTime > 0.f) Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.12f, 0.02f));
	C->SetMaterial(0, Mid);
	const FQuat Q = FQuat(ToCam, FMath::DegreesToRadians(Roll)) * Face;
	FLGSlash S;
	S.Mesh = C;
	S.Mid = Mid;
	S.Size = 230.f + Weight * 300.f; // loop 14: (was 170 + 220 w) "barely registers at gameplay distance"
	// the arc is a ring 0.36 x the quad's size from its centre, bulging along the quad's +X (the material's +U): shift the
	// centre back so the arc's crown runs through the contact (loop 20: it "floated on its own in mid-air")
	C->SetWorldLocationAndRotation(At + ToCam * 30.f - Q.RotateVector(FVector(1.f, 0.f, 0.f)) * (0.36f * S.Size * 0.85f), Q);
	S.Life = 0.38f + Weight * 0.2f; // loop 15: (was 0.24 + 0.12 w) "a thin orange arc that lasts one frame"
	// it appears half drawn at the contact (the first frames are the ones the eye catches) and sweeps on from there
	S.Age = S.Life * 0.3f;
	C->SetWorldScale3D(FVector(S.Size / 100.f));
	Slashes.Add(S);
}

void ULGComboComponent::SpawnFlash(const FVector& At, float Weight)
{
	if (!GetOwner()) return;
#if PLATFORM_ANDROID || PLATFORM_IOS
	// (the soak: under 10 fps through the raid's practice): two new movable point lights per blow cost the mobile
	// renderer a light-grid rebuild each time; on a phone the hit is its sparks, shake, stop and buzz
	// (a runtime test, so a Development library, which builds with -Werror, does not call the code below unreachable)
	if (FApp::IsGame()) return;
#endif
	UPointLightComponent* L = NewObject<UPointLightComponent>(GetOwner());
	if (!L) return;
	L->SetUsingAbsoluteLocation(true);
	L->SetupAttachment(GetOwner()->GetRootComponent());
	L->SetIntensityUnits(ELightUnits::Candelas);
	// a deep fire orange (loop 11: a paler orange at ~100 cd washed a struck foe's dark gear to flat tan, "gold dummies")
	L->SetLightColor(FuryTime > 0.f ? FLinearColor(1.f, 0.2f, 0.04f) : FLinearColor(1.f, 0.34f, 0.07f));
	L->SetAttenuationRadius(380.f + Weight * 520.f);
	L->SetSourceRadius(20.f);
	L->SetCastShadows(false);
	L->SetIntensity(0.f);
	L->RegisterComponent();
	L->SetWorldLocation(At);
	FLGFlash F;
	F.Light = L;
	// candelas against a ~10 lux sun: 40 cd half a metre from a foe is ~160 lux, sixteen suns (loops 9-13: struck foes
	// glowed solid orange); a few cd lights the snow round the contact and catches the body's edge
	F.Peak = 4.f + Weight * 16.f;
	F.Life = 0.12f + Weight * 0.1f;
	Flashes.Add(F);
}

void ULGComboComponent::TickSlashes(float Dt)
{
	for (int32 I = Flashes.Num() - 1; I >= 0; --I)
	{
		FLGFlash& F = Flashes[I];
		UPointLightComponent* L = F.Light.Get();
		F.Age += Dt;
		if (!L || F.Age >= F.Life)
		{
			if (L) L->DestroyComponent();
			Flashes.RemoveAt(I);
			continue;
		}
		// up in a frame, down over the rest
		const float P = F.Age / F.Life;
		L->SetIntensity(F.Peak * (P < 0.15f ? P / 0.15f : FMath::Square(1.f - (P - 0.15f) / 0.85f)));
	}
	for (int32 I = Slashes.Num() - 1; I >= 0; --I)
	{
		FLGSlash& S = Slashes[I];
		UStaticMeshComponent* C = S.Mesh.Get();
		S.Age += Dt;
		const float P = S.Age / S.Life;
		if (!C || P >= 1.f)
		{
			if (C) C->DestroyComponent();
			Slashes.RemoveAt(I);
			continue;
		}
		if (UMaterialInstanceDynamic* Mid = S.Mid.Get()) Mid->SetScalarParameterValue(TEXT("Progress"), P);
		C->SetWorldScale3D(FVector(S.Size / 100.f * (0.85f + 0.3f * P)));
	}
}

void ULGComboComponent::UpdateHeads()
{
	ALGCharacter* A = Arin();
	ULGTetherComponent* T = A ? A->GetTethers() : nullptr;
	if (!T) return;
	bool bOut[2] = { false, false }, bWind[2] = { false, false };
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	if (M && M->Weapon == LGCore::EWeapon::Tethers)
	{
		const FVector Base = Feet();
		for (int32 I = 0; I < static_cast<int32>(M->Heads.size()); ++I)
		{
			LGCore::Vec3 H;
			// v12: a hand whose head has not left yet is winding up (its brand heats toward 0.7)
			if (!LGCore::HeadAt(*M, I, Machine.GetActive().Time, &Machine.GetActive().State, H)) { bWind[M->Heads[I].Hand == LGCore::EHand::Left ? 1 : 0] = true; continue; }
			H = Reached(*M, H);
			const LGCore::HeadSpec& P = M->Heads[I];
			// seen from the shoulder camera a flat chest-high arc is edge-on: one straight bar across the screen. The
			// drawn brand (not the hit sweep) falls through the swing instead, high where it starts, low where it ends,
			// so each lash reads as a diagonal slash
			if (P.Kind == LGCore::EPathKind::Arc && FMath::Abs(P.To - P.From) > 1.0 && FMath::Abs(P.To - P.From) < 360.0)
			{
				const double Deg = FMath::RadiansToDegrees(FMath::Atan2(H.X, H.Z));
				const double Progress = FMath::Clamp(FMath::UnwindDegrees(Deg - P.From) / (P.To - P.From), 0.0, 1.0);
				H.Y += SlashTilt * (0.5 - Progress);
			}
			const int32 Hand = P.Hand == LGCore::EHand::Left ? 1 : 0;
			bOut[Hand] = true;
			T->SetHead(Hand, true, LG::MoveToWorld(H, Base, Yaw0));
		}
	}
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		if (!bOut[Hand]) T->SetHead(Hand, false, FVector::ZeroVector);
		T->SetWindup(Hand, bWind[Hand] && !bOut[Hand]);
	}
	T->SetHeat(FuryTime > 0.f ? 1.6f : 1.f);
	const LGCore::MoveSpec* Now = Machine.CurrentMove();
	T->SetAblaze(FuryTime > 0.f || (Now && Now->Weapon == LGCore::EWeapon::Tethers && (IsHeavyStagger(Now->Stagger) || Now->Plunge > 0) && (bOut[0] || bOut[1] || bWind[0] || bWind[1])));
	// (v12: the whole-chain glow is gone: only the last 1.2 m of a thrown chain burns, per link, in ULGTetherComponent)
}

void ULGComboComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ALGCharacter* A = Arin();
	if (!A) return;
	// the slashes burn out in real time, through hit-stop too (they are the contact frame's flash; loop 5 froze them
	// at Progress 0, where nothing is drawn)
	TickSlashes(FMath::Min(FApp::GetDeltaTime(), 0.05));
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	if (Dt <= 0.f) return; // hit-stop: the move, its sweeps and its timers are frozen with the body

	// owner state in, the machine steps, stamina back out
	Machine.bGrounded = A->IsGrounded();
	Machine.bFree = A->IsFreeToAttack() && (A->HasTethers() || A->HasHatchet()); // (nothing in hand before the raid; 1.0.34: Book Two's hatchet)
	Machine.Stamina = A->GetStamina();
	const LGCore::MoveSpec* Before = Machine.CurrentMove();
	const double T0 = Machine.GetActive().Time;
	Machine.Tick(Dt);
	A->SetStamina(static_cast<float>(Machine.Stamina));
	TickV07(Dt);

	if (const LGCore::MoveSpec* M = Machine.CurrentMove())
	{
		const double T = Machine.GetActive().Time;
		// spinning moves turn the body (move-space angles grow toward Arin's left = negative UE yaw)
		if (M->HasSpin()) A->SetActorRotation(FRotator(0.f, Yaw0 - static_cast<float>(Machine.SpinOffset()), 0.f));
		// a lunge leaps over the startup (Brand Lance: 1.6 m with 0.2 m of lift)
		if (M == Before && M->Lunge > 0 && A->IsGrounded() && T0 < M->Startup)
		{
			auto S = [](double U) { return LGCore::Smooth(U); };
			const double D = M->Lunge * (S(T / M->Startup) - S(T0 / M->Startup));
			A->AddActorWorldOffset(FRotator(0.f, Yaw0, 0.f).Vector() * static_cast<float>(D * 100.0), true);
		}
		// a move without a lunge steps toward the picked / soft foe a little past its reach (swept, over the startup)
		if (M == Before && AimStep > 0.f && M->Lunge <= 0 && A->IsGrounded() && T0 < M->Startup && M->Startup > 0)
		{
			auto S = [](double U) { return LGCore::Smooth(U); };
			const double D = AimStep * (S(FMath::Min(1.0, T / M->Startup)) - S(T0 / M->Startup));
			A->AddActorWorldOffset(FRotator(0.f, Yaw0, 0.f).Vector() * static_cast<float>(D * 100.0), true);
		}
	}
	TickSwing();
	UpdateHeads();
	// the move's v0.10 capture follows the move's own clock (warped so its strike meets the contact)
	if (const LGCore::MoveSpec* M = Machine.CurrentMove())
	{
		const LGCore::MoveState& St = Machine.GetActive().State;
		LGAnim::Drive(A, LG::ToName(M->Id), static_cast<float>(Machine.GetActive().Time), static_cast<float>(M->Total), St.bReleased ? static_cast<float>(St.ReleasedAt) : -1.f, St.bLanded ? static_cast<float>(St.LandT) : -1.f);
	}
	// standing still between moves Arin holds a weapon-ready stance (not Manny's arms-hanging idle)
	{
		// (not in a cutscene: the stance clip, stretched to 2 s and restarted every 2 s, read as a man who
		// "keeps swaying" through the dialogue; there he stands on the motion matching's calm idle)
		const bool bStand = !Machine.CurrentMove() && A->IsGrounded() && A->GetVelocity().Size2D() < 30.f && !A->IsCinematic() && !A->IsFinisherScene() // (nor over a finisher scene's clips)
			&& !A->AtPeace(); // (nor with his blades put away at a holy place)
		const UAnimInstance* Anim = A->GetMesh()->GetAnimInstance();
		// (the stance's capture is 1.67 s and holds two sways of the head and body; over 2 s that is a sway a
		// second. Over lg.ReadySeconds, 6 s, it is one every 3 s, a man breathing; and it loops in its montage now
		// (LGAnim.cpp) where it was started again every 2 s with a jolt)
		static const TAutoConsoleVariable<float> CVarReadySeconds(TEXT("lg.ReadySeconds"), 6.f, TEXT("How long one pass of Arin's weapon-ready stance takes, seconds (the capture is 1.67 s with two sways in it; it was 2)"));
		if (bStand && Anim && !Anim->IsAnyMontagePlaying()) LGAnim::Play(A, TEXT("ready"), FMath::Clamp(CVarReadySeconds.GetValueOnGameThread(), 1.f, 20.f));
		else if (!bStand && LGAnim::IsPlaying(A, TEXT("ready"))) LGAnim::Stop(A, TEXT("ready"), 0.15f);
	}
	// a ground strike commits the body (visual only, the mesh pivots at the feet): a sway back through the wind-up, a
	// pitch into the blow from contact, settling through the recovery. The v0.10 whips are arm-led and read as
	// "the same hunched pose" frame to frame without it (loops 9-13)
	{
		float Want = 0.f, TwistWant = 0.f;
		const LGCore::MoveSpec* M = Machine.CurrentMove();
		if (M && !M->bAir && A->IsGrounded() && M->Startup > 0.0)
		{
			const float T = static_cast<float>(Machine.GetActive().Time), S = static_cast<float>(M->Startup), Act = static_cast<float>(M->Active);
			// the wind-up coils back further (loop 17: was -0.35, "no coil-up before the swing")
			if (T < S) Want = -0.6f * FMath::SmoothStep(0.f, S, T);
			else
			{
				const float U = T - S;
				Want = FMath::Lerp(-0.6f, 1.f, FMath::Min(1.f, U / 0.06f)) * FMath::Exp(-FMath::Max(0.f, U - Act) * 6.f);
			}
			// and the hips and shoulders wind against the swing, then turn through it (the camera nudge gives its side)
			const float Side = FMath::Clamp(static_cast<float>(M->NudgeSide) * 2.f, -1.f, 1.f);
			TwistWant = -Side * Want;
		}
		Commit = FMath::FInterpTo(Commit, Want, Dt, 30.f);
		Twist = FMath::FInterpTo(Twist, TwistWant, Dt, 24.f);
		const FQuat Lean(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(CommitDeg * Commit));
		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(TwistDeg * Twist));
		// loop 23: the weight goes with it: back ~8 cm through the wind-up, forward 14 into the blow (the v0.10 captures
		// pin the hips; loops 1-22: "no body commitment, the hero's legs stay planted")
		const FVector Shift(14.f * Commit, 0.f, -96.f);
		LGMotion::SetBodyActorSpace(A->GetMesh(), Turn * Lean * FRotator(0.f, -90.f, 0.f).Quaternion(), &Shift);
	}

	if (FuryTime > 0.f)
	{
		FuryTime = FMath::Max(0.f, FuryTime - Dt);
		if (FuryTime <= 0.f)
		{
			if (FuryGlow.IsValid()) FuryGlow->End();
			for (UNiagaraComponent* N : FuryAura) if (IsValid(N)) N->Deactivate();
			FuryAura.Reset();
			LGAudio::StopLoop(FuryLoop, 0.4f);
			LGAudio::Event(this, TEXT("fury.end"), A->GetActorLocation(), 1.f);
		}
		Fury = FMath::Max(0.f, Fury - 10.f * Dt);
		if (FuryTime <= 0.f) Fury = 0.f;
	}
	// (a Fury cut short elsewhere, a defeat or a reset, never leaves its fire burning)
	else if (FuryLoop) LGAudio::StopLoop(FuryLoop, 0.3f);
	Counter.Update(GetWorld()->GetTimeSeconds());
}

// the swing is heard when the weapon moves: at the move's first active frame (its first head's ActiveStart, or
// the end of its startup), once per move. A tether move throws its hook instead; the Cyclone spins a loop until it ends
void ULGComboComponent::TickSwing()
{
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	ALGCharacter* A = Arin();
	if (!M || !A || bSwung) return;
	double At = M->Startup;
	for (const LGCore::HeadSpec& H : M->Heads)
		if (H.ActiveStart >= 0) At = FMath::Min(At, H.ActiveStart);
	if (Machine.GetActive().Time + 1e-6 < At) return;
	bSwung = true;
	const FString Id = UTF8_TO_TCHAR(M->Id.c_str());
	const FVector P = A->GetActorLocation();
	FName Ev = TEXT("swing.light");
	if (M->Weapon == LGCore::EWeapon::Sword) Ev = TEXT("swing.sword");
	else if (M->Hook != LGCore::EHook::None) Ev = TEXT("hook_out");
	else if (IsHeavyStagger(M->Stagger) || M->Plunge > 0) Ev = TEXT("swing.heavy");
	// (the move's own clock: hit-stop holds it, so it can lag the wall clock)
	LGAudio::Cause(A, TEXT("move.active"), P, FString::Printf(TEXT("%s@%.3f"), *Id, Machine.GetActive().Time));
	LGAudio::Event(this, Ev, P, 1.f, Id);
	if (M->bLoop && !SpinLoop) SpinLoop = LGAudio::EventLoop(this, TEXT("spin"), A->GetRootComponent(), 1.f);
}
