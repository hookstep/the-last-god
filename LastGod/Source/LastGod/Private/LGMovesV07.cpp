// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// moves: the scripted parts the move machine does not cover.
//   Hearthbreak (GB) seize, lift, slam; Cinder Hurl (GH) throw the seized foe into another; Chainfall (GC) hook, haul
//   overhead, slam; Pyre Bind (PB) zip up a broken giant and plunge; Cinder Maelstrom (EM) pull and burn, then burst;
//   Rift Brand (ER) a line of bursts ahead; Pyreshard (EP) a thrown brand that lodges and explodes; Kindling Dive (AJ)
//   dives forward; Searing Drag (DR) hauls every foe it strikes (in Strike).
// The rows live in Content/Data/Moveset.csv (DT_Moveset): timing, damage, cancels and shockwaves come from there.
#include "LGComboComponent.h"
#include "LGSolid.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGFX.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGTetherComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	bool IsMoveV07(const LGCore::MoveSpec& M, const char* Id) { return M.Id == Id; }
	const TCHAR* const PowerIdsV07[3] = { TEXT("EM"), TEXT("ER"), TEXT("EP") };
	constexpr float FuryDamageV07 = 1.4f; // as LGComboComponent.cpp's FuryDamage (one unity file: own name)
}

ALGEnemy* ULGComboComponent::GrabCandidate(FString* Verb) const
{
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const ALGCharacter* A = Arin();
	if (!Foes || !A || !A->HasTethers()) return nullptr;
	const FVector P = A->GetActorLocation();
	ALGEnemy *Broken = nullptr, *Near = nullptr, *Far = nullptr;
	float BrokenD = 400.f, NearD = 280.f, FarD = 1200.f;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		const FVector To = E->GetActorLocation() - P;
		const float D = FMath::Max(0.f, static_cast<float>(To.Size2D()) - (E->IsBigFoe() ? E->GetBodyRadius() * 100.f : 0.f));
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, To.Rotation().Yaw));
		if (E->IsBroken() && D < BrokenD && GetTable().Find("PB")) { BrokenD = D; Broken = E; }
		if (!E->IsOpen() || FMath::Abs(To.Z) > 250.f) continue;
		if (D < NearD && Off < 70.f && GetTable().Find("GB")) { NearD = D; Near = E; }
		else if (D >= 280.f && D < FarD && Off < 60.f && GetTable().Find("GC")) { FarD = D; Far = E; }
	}
	if (Broken) { if (Verb) *Verb = TEXT("Pyre Bind"); return Broken; }
	if (Near) { if (Verb) *Verb = TEXT("Seize"); return Near; }
	if (Far) { if (Verb) *Verb = TEXT("Chainfall"); return Far; }
	return nullptr;
}

bool ULGComboComponent::TryGrab()
{
	ALGCharacter* A = Arin();
	if (!A || !A->HasTethers() || Machine.Weapon != LGCore::EWeapon::Tethers || !A->IsFreeToAttack() || !A->IsGrounded()) return false;
	if (Machine.IsAttacking() && !LGCore::CanCancel(*Machine.CurrentMove(), Machine.GetActive().Time, LGCore::ECancel::Dodge)) return false;
	FString Verb;
	ALGEnemy* E = GrabCandidate(&Verb);
	if (!E) return false;
	const char* Id = E->IsBroken() ? "PB" : Verb == TEXT("Seize") ? "GB" : "GC";
	if (Machine.IsLocked(Id)) return false;
	Machine.Interrupt();
	A->SetActorRotation(FRotator(0.f, (E->GetActorLocation() - A->GetActorLocation()).Rotation().Yaw, 0.f));
	Machine.bGrounded = true;
	Machine.bFree = true;
	Machine.Stamina = A->GetStamina();
	PendingGrab = E;
	const bool bStarted = Machine.StartMove(Id, 0);
	PendingGrab.Reset();
	A->SetStamina(static_cast<float>(Machine.Stamina));
	return bStarted;
}

bool ULGComboComponent::TryPower(const TCHAR* Id)
{
	ALGCharacter* A = Arin();
	int32 Slot = -1;
	for (int32 I = 0; I < 3; ++I) if (FCString::Strcmp(Id, PowerIdsV07[I]) == 0) Slot = I;
	if (!A || Slot < 0 || !A->HasFire() || !A->HasTethers() || !A->IsGrounded() || !A->IsFreeToAttack()) return false;
	const std::string Key = TCHAR_TO_UTF8(Id);
	if (!GetTable().Find(Key) || Machine.IsLocked(Key)) return false;
	if (PowerCool[Slot] > 0.f)
	{
		LGAudio::Play(this, A->GetActorLocation(), { TEXT("denied") }, 0.5f, 0.f);
		return false;
	}
	if (Machine.IsAttacking() && !LGCore::CanCancel(*Machine.CurrentMove(), Machine.GetActive().Time, LGCore::ECancel::Block)) return false;
	Machine.Interrupt();
	Machine.bGrounded = true;
	Machine.bFree = true;
	Machine.Stamina = A->GetStamina();
	if (!Machine.StartMove(Key, 0)) return false;
	PowerCool[Slot] = PowerCooldownMax(Slot);
	return true;
}

void ULGComboComponent::HitWith(ALGEnemy* E, const LGCore::MoveSpec& Move, float Damage, ELGStagger Stagger, float Push, float HitStop, bool bReact, float Launch)
{
	ALGCharacter* A = Arin();
	if (!E || !A || E->IsDead()) return;
	FLGHit Hit;
	Hit.Damage = FMath::RoundToFloat(Damage * (FuryTime > 0.f ? FuryDamageV07 : 1.f) * DamageScaleFor(Move));
	Hit.Stagger = Stagger;
	Hit.Push = Push;
	Hit.Launch = Launch;
	Hit.HitStop = HitStop;
	Hit.Source = ELGSource::Heavy;
	Hit.bBreakPoise = true;
	Hit.bReact = bReact;
	Hit.MoveId = LG::ToName(Move.Id);
	Hit.From = A->GetActorLocation();
	Hit.Contact = E->GetActorLocation();
	const float Before = E->GetHealthFraction();
	const float Stop = E->ReceiveHit(Hit);
	Machine.NotifyConnected();
	Record(Move, Hit, Before > 0.f ? Hit.Damage : 0.f);
	AfterHit(E, Hit.Damage * (Before > 0.f ? 1.f : 0.f), Stop, 1.f, &Move);
}

// a held foe hits the ground: the move's damage, a knockdown that keeps it down, the impact's feel
void ULGComboComponent::SlamHeld(const LGCore::MoveSpec& Move, const FVector& At)
{
	ALGEnemy* E = GrabFoe.Get();
	ALGCharacter* A = Arin();
	bSlammed = true;
	if (!E || !A) return;
	FHitResult Ground;
	FVector Put = At;
	if (GetWorld()->LineTraceSingleByObjectType(Ground, At + FVector(0, 0, 300.f), At - FVector(0, 0, 600.f), FCollisionObjectQueryParams(ECC_WorldStatic)))
		Put.Z = Ground.ImpactPoint.Z + E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	// (a foe set down only where its body stands clear: a slam beside a rock left it inside the rock)
	LGSolid::Place(E, Put, nullptr, 150.f);
	E->ReleaseHeld(false);
	HitWith(E, Move, static_cast<float>(Move.Damage), ELGStagger::Knockdown, 0.f, static_cast<float>(Move.HitStop), false);
	E->ForceDown(1.6f);
	GrabFoe.Reset();
	if (ULGCameraRig* Rig = A->GetCameraRig())
	{
		Rig->AddTrauma(0.55f);
		Rig->FovKick(-8.f);
		Rig->Landing(0.25f);
	}
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
	{
		FX->Spawn(TEXT("shockwave"), Put - FVector(0, 0, 90.f), FRotator(0.f, Yaw0, 0.f), 1.f, 0.8f);
		FX->Spawn(TEXT("crack"), Put - FVector(0, 0, 90.f), FRotator(0.f, Yaw0, 0.f), 0.8f);
	}
	Scorch(Put - FVector(0, 0, 90.f), 80.f);
	LGAudio::Cause(this, TEXT("move.shockwave"), Put, TEXT("grab slam"));
	LGAudio::Event(this, TEXT("slam"), Put, 1.f, TEXT("grab slam"));
}

void ULGComboComponent::BeginV07(const LGCore::MoveSpec& Move)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	BurstsDone = MaelTicks = 0;
	bSlammed = bThrownHit = bFinisherStruck = false;
	if (IsMoveV07(Move, "GB") || IsMoveV07(Move, "GC") || IsMoveV07(Move, "PB"))
	{
		bSeized = false;
		GrabFoe = PendingGrab.IsValid() ? PendingGrab.Get() : GrabCandidate();
		if (ALGEnemy* E = GrabFoe.Get())
		{
			GrabFrom = E->GetActorLocation();
			A->SetImmune(static_cast<float>(Move.Total) + 0.2f);
			if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->DelayAttacks(static_cast<float>(Move.Total));
			if (ULGTetherComponent* T = A->GetTethers())
			{
				if (!IsMoveV07(Move, "GB")) T->HookLine(0, E, IsMoveV07(Move, "PB") ? 0.3f : 0.6f);
				T->HookLine(1, E, IsMoveV07(Move, "PB") ? 0.3f : IsMoveV07(Move, "GB") ? 0.2f : 0.6f);
			}
			if (IsMoveV07(Move, "PB"))
			{
				// both chains bind the shoulders and Arin zips up to its chest, 1.4 m off its front
				const FVector P = A->GetActorLocation(), At = E->GetActorLocation();
				FVector To = At + (P - At).GetSafeNormal2D() * (E->GetBodyRadius() * 100.f + 140.f);
				To.Z = P.Z + 240.f;
				A->Zip(To, true, 0.3f);
				E->FinishBreak();
				E->HoldStagger(2.f);
			}
		}
	}
	else if (IsMoveV07(Move, "GH"))
	{
		// keeps the foe Hearthbreak seized; thrown at 0.24 s
		bSeized = GrabFoe.IsValid() && GrabFoe->GetFoeState() == ELGFoeState::Held;
		UE_LOG(LogLastGod, Log, TEXT("Cinder Hurl: %s (grab foe %s, slammed %d)"), bSeized ? TEXT("throwing the seized foe") : TEXT("nothing seized"), GrabFoe.IsValid() ? *GrabFoe->GetName() : TEXT("none"), bSlammed ? 1 : 0);
	}
	else if (IsMoveV07(Move, "EM"))
	{
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("fury"), Feet(), FRotator(0.f, Yaw0, 0.f), 0.4f);
	}
	else if (IsMoveV07(Move, "EP"))
	{
		ShardLeft = -1.f;
		ShardFoe.Reset();
		bShardThrown = false;
	}
}

void ULGComboComponent::EndV07(const LGCore::MoveSpec& Move, bool bInterrupted)
{
	// a seized foe never stays held: Hearthbreak chaining into Cinder Hurl keeps it one tick (checked in TickV07)
	if ((IsMoveV07(Move, "GB") || IsMoveV07(Move, "GC") || IsMoveV07(Move, "GH")) && GrabFoe.IsValid() && !bSlammed) bReleaseCheck = true;
	(void)bInterrupted;
}

void ULGComboComponent::TickV07(float Dt)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	for (int32 I = 0; I < 3; ++I) PowerCool[I] = FMath::Max(0.f, PowerCool[I] - Dt * (FuryTime > 0.f ? 2.f : 1.f));
	const LGCore::MoveSpec* M = Machine.CurrentMove();
	const float T = M ? static_cast<float>(Machine.GetActive().Time) : 0.f;
	const FVector Fwd = FRotator(0.f, Yaw0, 0.f).Vector();
	const FVector P = A->GetActorLocation();

	// a seized foe whose grab ended without its slam or throw drops where it is
	if (bReleaseCheck)
	{
		bReleaseCheck = false;
		if (!(M && IsMoveV07(*M, "GH")) && GrabFoe.IsValid())
		{
			GrabFoe->ReleaseHeld(false);
			GrabFoe.Reset();
		}
	}

	// Cinder Hurl's thrown body: the first other foe it meets takes the blow with it
	if (ALGEnemy* Th = ThrownFoe.Get())
	{
		ThrownLeft -= Dt;
		if (ThrownLeft <= 0.f || (!Th->IsAirborne() && ThrownLeft < 1.2f)) ThrownFoe.Reset();
		else if (!bThrownHit)
			if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
				for (ALGEnemy* O : Foes->GetAlive())
				{
					if (O == Th || FVector::Dist(O->GetActorLocation(), Th->GetActorLocation()) > 110.f + O->GetBodyRadius() * 100.f) continue;
					bThrownHit = true;
					if (const LGCore::MoveSpec* GH = GetTable().Find("GH"))
					{
						HitWith(O, *GH, static_cast<float>(GH->Damage), ELGStagger::Knockdown, 1.4f, static_cast<float>(GH->HitStop));
						HitWith(Th, *GH, static_cast<float>(GH->Damage), ELGStagger::Knockdown, 0.f, 0.f);
					}
					break;
				}
	}

	// Pyreshard: the lodged brand bursts 0.6 s after it lands
	if (ShardLeft > 0.f && (ShardLeft -= Dt) <= 0.f)
		if (const LGCore::MoveSpec* EP = GetTable().Find("EP"))
		{
			if (ALGEnemy* Lodged = ShardFoe.Get()) ShardAt = Lodged->GetActorLocation() - FVector(0, 0, 90.f);
			LGCore::AreaSpec Burst;
			Burst.At = 0;
			Burst.Radius = 3.5;
			Burst.Damage = 30;
			Burst.Push = 2.5;
			Burst.Stagger = LGCore::EStagger::Knockdown;
			HandleAreaAt(*EP, Burst, ShardAt);
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
			{
				FX->Spawn(TEXT("fury"), ShardAt, FRotator::ZeroRotator, 0.5f);
				FX->Spawn(TEXT("hit"), ShardAt + FVector(0, 0, 80.f), FRotator(0.f, Yaw0, 0.f), 1.f);
			}
			if (ULGCameraRig* Rig = A->GetCameraRig()) { Rig->AddTrauma(0.7f); Rig->FovKick(-7.f); }
			ShardFoe.Reset();
		}

	if (!M) return;
	ALGEnemy* E = GrabFoe.Get();
	if (IsMoveV07(*M, "GB") && E)
	{
		if (!bSeized && T >= 0.18f) { bSeized = true; E->SetHeld(); UE_LOG(LogLastGod, Log, TEXT("Hearthbreak: seized at %.2f s"), T); }
		if (bSeized && !bSlammed)
		{
			// lifted by the throat from chest height to ~1.9 m, 0.9 m in front, then slammed down 1.6 m ahead
			const float U = FMath::Clamp((T - 0.18f) / 0.37f, 0.f, 1.f);
			const float Up = FMath::InterpEaseOut(20.f, 150.f, U, 2.f);
			{ const FVector Was = E->GetActorLocation(); LGSolid::Place(E, P + Fwd * 90.f + FVector(0, 0, Up), nullptr, 0.f, &Was); }
			E->SetActorRotation(FRotator(0.f, Yaw0 + 180.f, 0.f));
			if (T >= static_cast<float>(M->Startup)) SlamHeld(*M, P + Fwd * 160.f);
		}
	}
	else if (IsMoveV07(*M, "GH") && E && bSeized)
	{
		// swung down to chest height for the release (thrown from 1.5 m up it sailed over the foe it was aimed at)
		{ const FVector Was = E->GetActorLocation(); LGSolid::Place(E, P + Fwd * 90.f + FVector(0, 0, FMath::Lerp(150.f, 60.f, FMath::Clamp(T / FMath::Max(0.05f, static_cast<float>(M->Startup)), 0.f, 1.f))), nullptr, 0.f, &Was); }
		if (T >= static_cast<float>(M->Startup))
		{
			// thrown at the nearest other foe within 10 m, else straight ahead: 14 m/s out, 3 m/s up
			FVector Dir = Fwd;
			float Best = 1000.f;
			if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
				for (ALGEnemy* O : Foes->GetAlive())
					if (O != E && FVector::Dist2D(O->GetActorLocation(), P) < Best) { Best = FVector::Dist2D(O->GetActorLocation(), P); Dir = (O->GetActorLocation() - E->GetActorLocation()).GetSafeNormal2D(); }
			A->SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
			E->ReleaseHeld(true, Dir * 1400.f + FVector(0, 0, 120.f));
			HitWith(E, *M, 6.f, ELGStagger::Stagger, 0.f, static_cast<float>(M->HitStop) * 0.5f, false);
			ThrownFoe = E;
			ThrownLeft = 1.6f;
			bThrownHit = false;
			GrabFoe.Reset();
			bSeized = false;
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.45f);
		}
	}
	else if (IsMoveV07(*M, "GC") && E)
	{
		if (!bSeized && T >= 0.14f) { bSeized = true; E->SetHeld(); GrabFrom = E->GetActorLocation(); }
		if (bSeized && !bSlammed)
		{
			// a quadratic Bezier: from where it stood, over a point 3.4 m above Arin, down 2 m in front of him
			const float U = FMath::Clamp((T - 0.14f) / FMath::Max(0.05f, static_cast<float>(M->Startup) - 0.14f), 0.f, 1.f);
			const FVector C = P + FVector(0, 0, 340.f), D = P + Fwd * 200.f + FVector(0, 0, 40.f);
			const FVector At = FMath::Square(1.f - U) * GrabFrom + 2.f * (1.f - U) * U * C + U * U * D;
			{ const FVector Was = E->GetActorLocation(); LGSolid::Place(E, At, nullptr, 0.f, &Was); }
			if (T >= static_cast<float>(M->Startup)) SlamHeld(*M, P + Fwd * 200.f);
		}
	}
	else if (IsMoveV07(*M, "PB") && T > 3.f && !Machine.GetActive().State.bLanded)
	{
		// (a plunge that never lands, such as one stopped on the giant's own body, does not hold Arin forever)
		Machine.Interrupt();
		GrabFoe.Reset();
	}
	else if (IsMoveV07(*M, "PB") && !bFinisherStruck && E && Machine.GetActive().State.bLanded)
	{
		// the plunge lands: 12% of its health (at least 30) and a long slow beat
		bFinisherStruck = true;
		const float Dmg = FMath::Max(30.f, E->GetHealth() ? E->GetHealth()->GetMaxHealth() * 0.12f : 30.f);
		HitWith(E, *M, Dmg, ELGStagger::Heavy, 0.f, static_cast<float>(M->HitStop), true);
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->SlowMotion(0.3f, 0.6f);
		if (ULGCameraRig* Rig = A->GetCameraRig()) { Rig->AddTrauma(0.8f); Rig->FovKick(-10.f); }
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("fury"), Feet(), FRotator(0.f, Yaw0, 0.f), 0.8f);
		LGAnim::Play(E, TEXT("Foe_Bound"), 1.4f);
		GrabFoe.Reset();
	}
	else if (IsMoveV07(*M, "EM"))
	{
		// the burning ring drags small foes within 7 m in at 6 m/s (to 1.6 m) and burns everything near 4 times
		if (T >= 0.2f && T <= 1.f)
			if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			{
				const bool bTick = MaelTicks < 4 && T >= 0.3f + 0.2f * MaelTicks;
				if (bTick) ++MaelTicks;
				for (ALGEnemy* O : Foes->GetAlive())
				{
					const FVector To = P - O->GetActorLocation();
					const float D = To.Size2D();
					if (D > 700.f) continue;
					if (!O->IsBigFoe() && !O->IsAirborne() && D > 160.f) O->AddActorWorldOffset(To.GetSafeNormal2D() * FMath::Min(600.f * Dt, D - 160.f), true);
					if (bTick) HitWith(O, *M, 5.f, ELGStagger::Flinch, 0.f, 0.03f, true);
				}
			}
	}
	else if (IsMoveV07(*M, "ER"))
	{
		// after the first burst (the row's area at 0.48 s), four more run on along the facing, 0.06 s apart
		const float First = M->Area.Valid() ? static_cast<float>(M->Area.At) : 0.48f;
		while (BurstsDone < 4 && T >= First + 0.06f * (BurstsDone + 1))
		{
			++BurstsDone;
			LGCore::AreaSpec Burst = M->Area;
			Burst.Radius = 2.2;
			Burst.Damage = 24;
			const FVector Center = Feet() + Fwd * (180.f + 180.f * BurstsDone);
			HandleAreaAt(*M, Burst, Center);
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), Center, FRotator(0.f, Yaw0, 0.f), 0.7f);
			if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.2f);
		}
	}
	else if (IsMoveV07(*M, "EP") && !bShardThrown && T >= static_cast<float>(M->Startup))
	{
		bShardThrown = true;
		// the brand flies up to 12 m along the aim (the nearest foe in a 25 degree cone) and lodges
		ALGEnemy* Hit = nullptr;
		float Best = 1200.f;
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (ALGEnemy* O : Foes->GetAlive())
			{
				const FVector To = O->GetActorLocation() - P;
				if (To.Size2D() < Best && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw0, To.Rotation().Yaw)) < 25.f) { Best = To.Size2D(); Hit = O; }
			}
		ShardAt = Hit ? Hit->GetActorLocation() - FVector(0, 0, 90.f) : Feet() + Fwd * 1200.f;
		ShardFoe = Hit;
		ShardLeft = 0.6f;
		if (Hit)
		{
			HitWith(Hit, *M, static_cast<float>(M->Damage), ELGStagger::Stagger, 0.f, static_cast<float>(M->HitStop));
			if (ULGTetherComponent* Tt = A->GetTethers()) Tt->HookLine(0, Hit, 0.85f);
		}
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), ShardAt + FVector(0, 0, 60.f), FRotator(0.f, Yaw0, 0.f), 0.5f);
	}
	else if (IsMoveV07(*M, "AK") && T < static_cast<float>(M->Startup + M->Active))
	{
		// Ember Spike: the juggled foe is drawn into the spike's arc (1.4 m in front, at Arin's height) before it lands
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
		{
			ALGEnemy* Best = nullptr;
			float BestD = 450.f;
			for (ALGEnemy* O : Foes->GetAlive())
				if (O->IsAirborne() && FVector::Dist(O->GetActorLocation(), P) < BestD) { BestD = FVector::Dist(O->GetActorLocation(), P); Best = O; }
			if (Best)
			{
				const FVector Want = P + Fwd * 140.f + FVector(0, 0, 20.f);
				Best->SetActorLocation(FMath::VInterpTo(Best->GetActorLocation(), Want, Dt, 14.f), true);
			}
		}
	}
	else if (IsMoveV07(*M, "AJ") && !Machine.GetActive().State.bLanded && !A->IsGrounded())
	{
		// Kindling Dive: dives forward along the facing at its Lunge speed (7 m/s) until it lands
		UCharacterMovementComponent* Move = A->GetCharacterMovement();
		Move->Velocity.X = Fwd.X * static_cast<float>(M->Lunge) * 100.f;
		Move->Velocity.Y = Fwd.Y * static_cast<float>(M->Lunge) * 100.f;
	}
}
