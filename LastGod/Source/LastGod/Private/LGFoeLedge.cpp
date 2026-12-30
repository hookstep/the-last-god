// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// a ledge between a foe and Arin (LGCore/LGFoeLedge.h, lg.FoeLedge): when his blows are held, and his leap up or down to him
#include "LGCore/LGFoeLedge.h"
#include "LGEnemy.h"

#include "LGAnim.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCharacter.h"
#include "LGCore/LGFoeNet.h"
#include "LGPlayBounds.h"
#include "LGSolid.h"
#include "LastGod.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarFoeLedge(TEXT("lg.FoeLedge"), 1, TEXT("no foe strikes through the height of a ledge: he gives ground, leaps to Arin, and only if neither helps for 3 s his blows count as before; when nothing at all has happened for 12 s he goes round and comes back beside Arin (0: as before)"));
}

// the height of what a body stands on at a place, between two heights; bStands: and only what it can stand on
bool ALGEnemy::LedgeGround(const FVector& At, float HighZ, float LowZ, float& OutZ, bool bStands) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFoeLedge), false, this);
	Q.AddIgnoredActor(Arin());
	if (const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
		for (const ALGEnemy* E : Tokens->GetAlive()) Q.AddIgnoredActor(E);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, HighZ), FVector(At.X, At.Y, LowZ), ECC_Pawn, Q) || (bStands && (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.7f))) return false;
	OutZ = static_cast<float>(Hit.ImpactPoint.Z);
	return true;
}

void ALGEnemy::TickLedge(float Dt)
{
	const ALGCharacter* A = Arin();
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	AsideLeft -= Dt;
	if (CVarFoeLedge.GetValueOnGameThread() == 0 || !A || !Tokens || bDummy || IsBoss() || IsGiant() || GuardMount.IsValid() || Tokens->IsHeldBack()) { Ledge = LGCore::FoeLedge(); AsideLeft = 0.f; return; }
	const bool bTurn = Tokens->HoldsToken(this) && !IsPressing();
	if (!A->GetCharacterMovement()->IsMovingOnGround() || !GetCharacterMovement()->IsMovingOnGround()) { Ledge.Air(Dt, bTurn); return; } // (a jump is no ledge)
	const FVector His = A->GetActorLocation(), Way = (GetActorLocation() - His) * FVector(1.f, 1.f, 0.f);
	const float HisZ = static_cast<float>(His.Z) - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), MyZ = GetFeetZ(), DistM = static_cast<float>(Way.Size()) / 100.f;
	const bool bHeld = LedgeHolds(), bWas = Ledge.bWall;
	const bool bOther = Ledge.bWall && Tokens->GetAlive().ContainsByPredicate([&](const ALGEnemy* E)
		{ return E != this && Tokens->HoldsToken(E) && LGCore::FoeLedge::Fights((HisZ - E->GetFeetZ()) / 100.f, static_cast<float>(FVector::Dist2D(His, E->GetActorLocation())) / 100.f, E->GetIdleTime()); });
	Ledge.Step(Dt, (HisZ - MyZ) / 100.f, DistM, bTurn, bOther, [&]
	{
		return LGCore::FoeLedge::Walled(DistM, HisZ / 100.f, MyZ / 100.f, [&](float M, float& UpM)
		{
			float Z = 0.f;
			if (!LedgeGround(His + Way * (M / DistM), FMath::Max(HisZ, MyZ) + 100.f, FMath::Min(HisZ, MyZ) - 100.f, Z)) return false;
			UpM = Z / 100.f;
			return true;
		});
	});
	if (bHeld && Ledge.bWall && !LedgeHolds())
	{
		UE_LOG(LogLastGod, Log, TEXT("FoeLedge: %s found no way to Arin, %.1f m %s him: his blows count again"), *GetName(), FMath::Abs(HisZ - MyZ) / 100.f, HisZ > MyZ ? TEXT("over") : TEXT("under"));
	}
	else if (Ledge.bWall && !bWas)
	{
		UE_LOG(LogLastGod, Log, TEXT("FoeLedge: %s, Arin %.1f m %s him and %.1f m away at %s"), *GetName(), FMath::Abs(HisZ - MyZ) / 100.f, HisZ > MyZ ? TEXT("over") : TEXT("under"), DistM, *His.ToCompactString());
	}
}

// he gives ground, but never over an edge behind him: there he waits where he is
FVector ALGEnemy::LedgeStand(float Dist, const FVector& U) const
{
	const float Go = FMath::Clamp((Dist - Ledge.Stand()) * 2.5f, -2.4f, 3.1f);
	float Z = 0.f;
	return Go < 0.f && !LedgeGround(GetActorLocation() - U * 80.f, GetFeetZ() + 100.f, GetFeetZ() - LGCore::FoeLedge::HighM * 100.f, Z) ? FVector::ZeroVector : U * Go;
}

// nobody reaches Arin any more (ALGChapterDirector::TickFoeNet): he walks out of the lens's view, to climb up beside him from there
void ALGEnemy::GoRound(const FVector& Way)
{
	if (AsideLeft <= 0.f) UE_LOG(LogLastGod, Log, TEXT("FoeLedge: %s goes round, out of the picture, from %s"), *GetName(), *GetActorLocation().ToCompactString());
	AsideLeft = 0.3f;
	AsideWay = Way;
}

FVector ALGEnemy::AsideWant() const
{
	// (round an edge before him, and never over it)
	for (const float Turn : { 0.f, 50.f, -50.f })
	{
		float Z = 0.f;
		const FVector Way = AsideWay.RotateAngleAxis(Turn, FVector::UpVector);
		if (LedgeGround(GetActorLocation() + Way * 80.f, GetFeetZ() + 100.f, GetFeetZ() - LGCore::FoeLedge::HighM * 100.f, Z)) return Way * static_cast<float>(LGCore::FoeNet::AsideMps);
	}
	return FVector::ZeroVector;
}

// (a thorn line goes up a ledge: while he makes one he is in the fight, as one who shoots is)
bool ALGEnemy::IsWalledOff() const { return Ledge.Apart() && !(IsPressing() && KindAttack == TEXT("thorns")); }

// a place beside Arin, on his level, free, and with the whole arc to it clear: he leaps there. False: there is none from here, among
// the few he looks at in this frame (FoeLedge::LookSpots). What costs least is asked first
bool ALGEnemy::LeapToArin()
{
	using FL = LGCore::FoeLedge;
	const ALGCharacter* A = Arin();
	const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!A || !Tokens || !A->GetCharacterMovement()->IsMovingOnGround() || !GetCharacterMovement()->IsMovingOnGround()) return false;
	const FVector From = GetActorLocation(), Side = ((From - A->GetActorLocation()) * FVector(1.f, 1.f, 0.f)).GetSafeNormal();
	const FVector Feet = A->GetActorLocation() - FVector(0.f, 0.f, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), FeetZ = static_cast<float>(Feet.Z);
	const ALGPlayBounds* Bounds = ALGPlayBounds::Get(GetWorld());
	for (int32 K = Ledge.At; K < FMath::Min(Ledge.At + FL::LookSpots, FL::Spots); ++K)
	{
		float Deg = 0.f, M = 0.f, Z = 0.f;
		FL::Spot(K, Deg, M);
		const FVector Out = Side.RotateAngleAxis(Deg, FVector::UpVector), At = Feet + Out * (M * 100.f);
		if (!LedgeGround(At, FeetZ + 100.f, FeetZ - 100.f, Z, true) || FMath::Abs(Z - FeetZ) > FL::LevelM * 100.f) continue;
		const FVector To(At.X, At.Y, Z + Half + 3.f), Way = (To - From) * FVector(1.f, 1.f, 0.f);
		FL::Arc Arc;
		if (!FL::Throw(static_cast<float>(To.Z - From.Z) / 100.f, static_cast<float>(Way.Size()) / 100.f, Arc, Ledge.Rise())) continue;
		if (Tokens->GetAlive().ContainsByPredicate([&](const ALGEnemy* E) { return E != this && FVector::Dist2D(E->GetActorLocation(), To) < 110.f; })) continue;
		if (FL::Walled(M, 0.f, (Z - FeetZ) / 100.f, [&](float WayM, float& UpM)
		{
			float GroundZ = 0.f;
			if (!LedgeGround(Feet + Out * (WayM * 100.f), FeetZ + 100.f, FeetZ - 100.f, GroundZ)) return false;
			UpM = (GroundZ - FeetZ) / 100.f;
			return true;
		}, FL::WalkM)) continue;
		if ((Bounds && Bounds->HasArea() && Bounds->OutsideBy(To) > 0.f) || LGSolid::Blocked(this, To)) continue;
		constexpr int32 Chords = 8;
		const auto On = [&](int32 I) { const float S = Arc.T * I / Chords; return From + Way * (static_cast<float>(I) / Chords) + FVector(0.f, 0.f, Arc.UpAt(S) * 100.f + 3.f); };
		bool bClear = true;
		for (int32 I = 0; I < Chords && bClear; ++I) bClear = LGSolid::PathClear(this, On(I), On(I + 1), 4.f, A);
		if (!bClear) continue;
		if (LGAnim::IsPlaying(this, TEXT("Foe_Ready"))) LGAnim::Stop(this, TEXT("Foe_Ready"), 0.15f);
		SetActorRotation(FRotator(0.f, Way.Rotation().Yaw, 0.f));
		GetCharacterMovement()->StopMovementImmediately();
		LaunchCharacter(Way.GetSafeNormal() * (Arc.Along * 100.f) + FVector(0.f, 0.f, Arc.Up * 100.f), true, true);
		EvadeLeft = FMath::Max(EvadeLeft, Arc.T + 0.1f); // (as a roll: it chases again when it lands)
		Ledge.Leapt();
		LGAnim::Play(this, TEXT("Foe_Dodge"), Arc.T);
		LGAudio::Event(this, TEXT("jump"), GetActorLocation(), 1.f, TEXT("foe leaps a ledge"));
		UE_LOG(LogLastGod, Log, TEXT("FoeLedge: %s leaps %.1f m %s to Arin, %.1f m in %.2f s, after %.1f s"), *GetName(), FMath::Abs(To.Z - From.Z) / 100.f, To.Z > From.Z ? TEXT("up") : TEXT("down"), Way.Size() / 100.f, Arc.T, Ledge.For);
		return true;
	}
	Ledge.Missed();
	return false;
}
