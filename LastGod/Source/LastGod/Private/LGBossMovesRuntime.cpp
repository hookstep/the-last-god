// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ALGEnemy playing
// LGCore/LGBossMoves.h for every boss with what the game already has: the dodge and the heavy clips, shoves and leaps, the
// shockwave, flame and ground-crack effects, the tell glow, the ring of marks on the ground. Arin's side of the grab (held,
// slammed down, up again) is at the end of this file.
#include "LGEnemy.h"
#include "LGAttackTokenSubsystem.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCharacter.h"
#include "LGFX.h"
#include "LGFilmMarks.h"
#include "LGHealthComponent.h"
#include "LGSolid.h"
#include "LGComboComponent.h"
#include "LGCameraRig.h"
#include "LGChapter.h"
#include "LGGameMode.h"
#include "LGHelpRuntime.h"
#include "LGAttackTokenSubsystem.h"
#include "LGGameplay.h"
#include "LGCore/LGBossLand.h"
#include "LGCore/LGBossSeen.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

using BMv = LGCore::BossMoves;

namespace
{
	TAutoConsoleVariable<int32> CVarBossMoves(TEXT("lg.BossMoves"), 1, TEXT("1.0.42: every boss keeps moving and uses power moves (repositions, dodges, grab and slam, vanish strike, the hammer boss's leap smash, faster phases); 0 plays the bosses as 1.0.41"));
	const FLinearColor BossGrabBlue(0.3f, 0.6f, 1.f), BossLeapRed(1.f, 0.12f, 0.04f), BossVanishPale(0.75f, 0.85f, 1.f);
	const int32 BossRingMarks = 16;
	constexpr float BossSummaryEvery = 15.f;
	// (engine run b14): LGCore/LGBossLand.h
	TAutoConsoleVariable<int32> CVarBossLand(TEXT("lg.BossLand"), 1, TEXT("1.0.49 gates-3: a boss's leap comes down where his whole body stands on one floor (its ring moves there when it stops following Arin), and is over only when his movement stands him on a floor; 0: as before (where the ring was, over at the first touch)"));

	FVector BossFlat(const FVector& V) { return FVector(V.X, V.Y, 0.f).GetSafeNormal(); }

	// (the landing's sweeps and traces: his capsule's own channel and answers, every body let through, as LGSolid's)
	FCollisionResponseParams BossLandResponses(const UCapsuleComponent* Cap)
	{
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		RP.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Destructible, ECR_Ignore);
		return RP;
	}
}

bool ALGEnemy::BossWedged() const
{
	// walking with no floor the movement stands him on: the engine's falling landed a capsule stuck on an edge or
	// between two faces without asking for one (UCharacterMovementComponent::PhysFalling: bDitch or Hit.Time 0), and
	// entering walking found the rim's rule saying no floor there. A later step drops him
	const UCharacterMovementComponent* Mv = GetCharacterMovement();
	return Mv && Mv->IsMovingOnGround() && !Mv->CurrentFloor.IsWalkableFloor();
}

bool ALGEnemy::BossNoFloor() const
{
	// (lg.BossLand 0: a leap ends at the first touch, as before)
	return CVarBossLand.GetValueOnGameThread() != 0 && BossWedged();
}

FVector ALGEnemy::BossLandingFor(const FVector& Aim)
{
	// the nearest spot round the aim where his whole body stands on one floor, reached clear along the leap's arc
	// (LGCore::BossLand::Choose: every ring round the aim gets its arcs swept, QueryBudget scene queries at most); the
	// nearest that stands when no arc is clear; the aim itself when none stands
	namespace BL = LGCore::BossLand;
	if (CVarBossLand.GetValueOnGameThread() == 0) return Aim;
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const UCharacterMovementComponent* Mv = GetCharacterMovement();
	UWorld* W = GetWorld();
	if (!Cap || !Mv || !W) return Aim;
	const float R = Cap->GetScaledCapsuleRadius(), Half = Cap->GetScaledCapsuleHalfHeight(), WalkableZ = Mv->GetWalkableFloorZ();
	const ECollisionChannel Ch = Cap->GetCollisionObjectType();
	const FCollisionResponseParams RP = BossLandResponses(Cap);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBossLand), false, this);
	const FCollisionShape Body = FCollisionShape::MakeCapsule(R, Half);
	const FVector From = GetActorLocation();
	const float AirT = BMv::LeapAir, Grav = -W->GetGravityZ() * Mv->GravityScale;
	// (the spots' directions are the leap's own: beyond the aim, either side, short of it)
	const float Heading = FVector::Dist2D(From, Aim) > 1.f ? static_cast<float>(FMath::Atan2(Aim.Y - From.Y, Aim.X - From.X)) : FMath::DegreesToRadians(static_cast<float>(GetActorRotation().Yaw));
	const BL::V3 F3{ static_cast<float>(From.X), static_cast<float>(From.Y), static_cast<float>(From.Z) };
	// where his capsule rests on each spot looked at
	FVector Rests[BL::SpotMax];
	for (FVector& V : Rests) V = Aim + FVector(0, 0, Half);
	const double T0 = FPlatformTime::Seconds();
	const BL::Pick Pk = BL::Choose(R, WalkableZ,
		[&](int32 I)
		{
			// his capsule set down on the spot from RiseCm over the aim's ground
			float Ox = 0.f, Oy = 0.f;
			BL::SpotOffset(I, R, Heading, Ox, Oy);
			const FVector Pt(Aim.X + Ox, Aim.Y + Oy, Aim.Z);
			BL::Spot S;
			FHitResult Hit;
			const bool bDown = W->SweepSingleByChannel(Hit, Pt + FVector(0, 0, Half + BL::RiseCm), Pt + FVector(0, 0, Half - BL::RiseCm), FQuat::Identity, Ch, Body, Q, RP);
			S.bInside = bDown && Hit.bStartPenetrating;
			S.bRests = bDown && !Hit.bStartPenetrating;
			Rests[I] = S.bRests ? Hit.Location : Pt + FVector(0, 0, Half);
			if (S.bRests)
			{
				S.TouchOutCm = static_cast<float>(FVector::Dist2D(Hit.ImpactPoint, Rests[I]));
				S.TouchNormalZ = static_cast<float>(Hit.ImpactNormal.Z);
			}
			return S;
		},
		[&](int32 I, int32 K)
		{
			// chord K of the leap's arc to where he rests there, his capsule clear of the scenery (LGSolid::PathClear)
			const BL::V3 T3{ static_cast<float>(Rests[I].X), static_cast<float>(Rests[I].Y), static_cast<float>(Rests[I].Z) };
			const BL::V3 A0 = BL::ArcAt(F3, T3, AirT, Grav, AirT * K / BL::ArcSteps), A1 = BL::ArcAt(F3, T3, AirT, Grav, AirT * (K + 1) / BL::ArcSteps);
			return LGSolid::PathClear(this, FVector(A0.X, A0.Y, A0.Z), FVector(A1.X, A1.Y, A1.Z), BL::ArcSkinCm);
		},
		[&](int32 I, int32 K, float& GapCm)
		{
			// the floor under footprint point K, from his hips (inside his capsule: clear)
			float Ox = 0.f, Oy = 0.f;
			BL::FootOffset(K, R, Ox, Oy);
			const FVector Up(Rests[I].X + Ox, Rests[I].Y + Oy, Rests[I].Z);
			const float Foot = static_cast<float>(Rests[I].Z) - Half;
			FHitResult Under;
			const bool bFloor = W->LineTraceSingleByChannel(Under, Up, FVector(Up.X, Up.Y, Foot - BL::RiseCm), Ch, Q, RP) && !Under.bStartPenetrating;
			GapCm = bFloor ? Foot - static_cast<float>(Under.ImpactPoint.Z) : 0.f;
			return bFloor;
		});
	const double Us = (FPlatformTime::Seconds() - T0) * 1e6;
	const FString AimSaid = FString(UTF8_TO_TCHAR(BL::VerdictName(Pk.AimIs))) + (Pk.AimIs == BL::EVerdict::Stands && !Pk.bAimArcClear ? TEXT(", its arc meets scenery") : TEXT(""));
	const FString Cost = FString::Printf(TEXT("%d spots looked at, %d arcs, %d queries, %.0f us%s"), Pk.Looked, Pk.Arcs, Pk.Queries, Us, Pk.bBudget ? TEXT(", out of queries") : TEXT(""));
	if (Pk.Spot < 0)
	{
		UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s leap: no spot his body stands on within %.0f cm of its aim (the aim: %s; %s): lands as aimed"), *LookKey(), BL::RingShare[BL::Rings - 1] * R, *AimSaid, *Cost);
		return Aim;
	}
	const FVector Feet = Rests[Pk.Spot] - FVector(0, 0, Half);
	UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s leap lands %.0f cm from its aim%s (the aim: %s; %s)"), *LookKey(), FVector::Dist2D(Feet, Aim), Pk.bClear ? TEXT("") : TEXT(", its arc meets scenery"), *AimSaid, *Cost);
	return Feet;
}

void ALGEnemy::NoteBossStruck()
{
	if (!IsBoss() || !bBossProfileSet) return;
	// a boss that stands and fights (Mardun) is never untouchable: frozen by the hook (or broken under the
	// beatdown) he takes the whole string; free, the fourth blow in a row is answered with the burst (Decide)
	if (!BossProfile.bEscapes)
	{
		if (FrozenLeft > 0.f || MardunFinish.Active()) { BossMovesState.InRow = 0; BossMovesState.LastHit = GetWorld()->GetTimeSeconds(); return; }
		BossMovesState.OnHit(GetWorld()->GetTimeSeconds());
		if (Kind == ELGFoeKind::Thornwarden && IsExposed()) { ThornTail.Hit(BossMovesState.InRow); ThornProbe.TailMostInRow = FMath::Max(ThornProbe.TailMostInRow, BossMovesState.InRow); }
		return;
	}
	// the fourth blow in a row: untouchable at once (the next can't land before his escape next tick), and out he goes
	// (rule 3: not out of his opening: there Decide clears the count and the next blow lands too)
	if (BossMovesState.OnHit(GetWorld()->GetTimeSeconds()) && !InOpening())
	{
		EvadeLeft = FMath::Max(EvadeLeft, 0.5f);
		bBossMustEscape = true;
	}
}

bool ALGEnemy::BossWallBehind() const
{
	// eight rays at hip height to WallNearM past his capsule: a wall in the half turned from Arin, or walls on two sides
	const ALGCharacter* A = Arin();
	const FVector From = GetActorLocation();
	const FVector Back = A ? -BossFlat(A->GetActorLocation() - From) : -GetActorForwardVector();
	const float Reach = GetCapsuleComponent()->GetScaledCapsuleRadius() + BMv::WallNearM * 100.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBossWall), false, this);
	if (A) Q.AddIgnoredActor(A);
	int32 Walls = 0;
	bool bBehind = false;
	for (int32 K = 0; K < 8; ++K)
	{
		const FVector Dir = FRotator(0.f, 45.f * K, 0.f).Vector();
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Dir * Reach, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
		if (FMath::Abs(Hit.ImpactNormal.Z) > 0.7f) continue; // (the ground or a ledge's top, not a wall)
		++Walls;
		if (FVector::DotProduct(Dir, Back) > 0.5f) bBehind = true;
	}
	return bBehind || Walls >= 2;
}

FVector ALGEnemy::BossOpenGround(float FarM) const
{
	// twelve directions: the clear run, ground under the far end (never into a chasm), not through Arin, and for a boss
	// with a home ring (a later boss's spire) not off it
	const ALGCharacter* A = Arin();
	const FVector From = GetActorLocation();
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector ToArin = A ? BossFlat(A->GetActorLocation() - From) : GetActorForwardVector();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBossOpen), false, this);
	if (A) Q.AddIgnoredActor(const_cast<ALGCharacter*>(A));
	FVector Best = From;
	float BestScore = -1e9f;
	for (int32 K = 0; K < 12; ++K)
	{
		const FVector Dir = FRotator(0.f, 30.f * K, 0.f).Vector();
		FHitResult Hit;
		const FVector End = From + Dir * FarM * 100.f;
		const float Clear = GetWorld()->SweepSingleByObjectType(Hit, From, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.8f), Q)
			? Hit.Distance : FarM * 100.f;
		if (Clear < 250.f) continue;
		FVector To = From + Dir * (Clear - 80.f);
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, To + FVector(0, 0, 200.f), To - FVector(0, 0, HalfH + 300.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
		if (Ground.ImpactPoint.Z < From.Z - HalfH - 150.f) continue; // (a drop: a chasm or a lower ledge)
		To.Z = Ground.ImpactPoint.Z + HalfH + 5.f;
		if (!BossHome.IsZero() && FVector::Dist2D(To, BossHome) > 900.f) continue;
		const float Toward = FVector::DotProduct(Dir, ToArin);
		const float ArinM = A ? FVector::Dist2D(To, A->GetActorLocation()) / 100.f : 5.f;
		// open ground, across or a little back from Arin, and 3-7 m from him so the fight goes on
		const float Score = Clear / 100.f - 3.f * FMath::Max(0.f, Toward - 0.3f) - FMath::Abs(ArinM - 5.f);
		if (Score > BestScore) { BestScore = Score; Best = To; }
	}
	return Best;
}

// a wind-up shows the marks every frame. The ground is traced as they are laid and again only when they have moved
// (LGCore::FoeBrain::MarkState); in between they slide or only glow, with one glow for all of them
void ALGEnemy::LayBossMarks(const LGCore::FoeBrain::MarkPlace& Now, float Glow, const FLinearColor& Color, const FVector& Scale, float FloorZ, TFunctionRef<FVector(int32, float&)> Place)
{
	using EWork = LGCore::FoeBrain::EMarkWork;
	if (BossRingMid) BossRingMid->SetVectorParameterValue(TEXT("Ember"), Color * (2.f + 6.f * Glow));
	const EWork Work = BossMarks.Need(Now);
	if (Work == EWork::Glow) return;
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBossRing), false, this);
	for (int32 K = 0; K < BossRing.Num(); ++K)
	{
		UStaticMeshComponent* C = BossRing[K];
		if (!C) continue;
		float Yaw = 0.f;
		FVector P = Place(K, Yaw);
		if (Work == EWork::Slide) P.Z = C->GetComponentLocation().Z;
		else
		{
			FHitResult Hit;
			P.Z = GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 250.f), P - FVector(0, 0, 450.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? Hit.ImpactPoint.Z + 3.f : FloorZ + 3.f;
		}
		C->SetWorldTransform(FTransform(FRotator(0.f, Yaw, 0.f), P, Scale));
		if (!C->IsVisible()) C->SetVisibility(true);
	}
}

void ALGEnemy::ShowBossRing(const FVector& Centre, float RadiusM, float Glow, const FLinearColor& Color, float ArcYaw, float ArcHalfDeg)
{
	if (Glow <= 0.f)
	{
		if (BossMarks.bUp) for (UStaticMeshComponent* C : BossRing) if (C) C->SetVisibility(false);
		BossMarks.Down();
		return;
	}
	// (r2: on an arc, the marks spread over it; a full ring as before)
	const bool bArc = ArcHalfDeg < 179.f;
	const int32 N = BossRing.Num();
	LayBossMarks({ static_cast<float>(Centre.X / 100.0), static_cast<float>(Centre.Y / 100.0), ArcYaw, RadiusM, ArcHalfDeg, false }, Glow, Color, FVector(0.55f, 0.12f, 0.03f), Centre.Z, [&](int32 K, float& Yaw)
	{
		const float Ang = bArc ? ArcYaw - ArcHalfDeg + 2.f * ArcHalfDeg * K / FMath::Max(1, N - 1) : 360.f * K / N;
		Yaw = Ang + 90.f;
		return Centre + FRotator(0.f, Ang, 0.f).Vector() * RadiusM * 100.f;
	});
}

void ALGEnemy::ShowBossLine(const FVector& From, const FVector& To, float Glow, const FLinearColor& Color, float HalfWidthM)
{
	if (Glow <= 0.f) { ShowBossRing(FVector::ZeroVector, 0.f, 0.f); return; }
	const FVector D = To - From;
	const float Way = D.Rotation().Yaw;
	// (with a width the marks run down both edges of the lane, so it shows how far aside is out of it)
	const bool bEdges = HalfWidthM > 0.f;
	const FVector Edge = FVector::CrossProduct(FVector::UpVector, D.GetSafeNormal2D()) * HalfWidthM * 100.f;
	const int32 Rows = bEdges ? FMath::Max(1, BossRing.Num() / 2) : BossRing.Num();
	LayBossMarks({ static_cast<float>(From.X / 100.0), static_cast<float>(From.Y / 100.0), Way, static_cast<float>(D.Size2D() / 100.0), 0.f, true }, Glow, Color, FVector(0.4f, 0.14f, 0.03f), From.Z, [&](int32 K, float& Yaw)
	{
		Yaw = Way;
		return From + D * (((bEdges ? K / 2 : K) + 0.5f) / Rows) + Edge * (K % 2 ? 1.f : -1.f);
	});
}

void ALGEnemy::LogBossSummary(const TCHAR* Why)
{
	if (!bBossProfileSet || (bBossSummaryLogged && FCString::Strcmp(Why, TEXT("running")) != 0)) return;
	if (FCString::Strcmp(Why, TEXT("running")) != 0) bBossSummaryLogged = true;
	const std::string S = BMv::Summary(TCHAR_TO_UTF8(*LookKey()), BossMovesState.C, BossMovesState.Phase);
	UE_LOG(LogLastGod, Log, TEXT("%s (%s)"), UTF8_TO_TCHAR(S.c_str()), Why);
	// the Thornwarden's own record beside it (LGCore/LGThornFight.h; Tools/thornwarden_gate.py)
	LogThornSummary(Why);
}

void ALGEnemy::EndBossMove()
{
	if (ALGCharacter* A = Arin(); A && A->IsSeized()) A->SlamDown(this, 0.f, 0.3f); // (never left holding him)
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
	SetTell(0.f, FLinearColor::White);
	BossMove = BMv::EMove::None;
	BossMoveT = 0.f;
	BossMoveStep = 0;
	bRushing = false;
}

void ALGEnemy::StartBossMove(BMv::EMove M, const FVector& ToArin)
{
	BossMove = M;
	BossMoveT = 0.f;
	BossMoveStep = 0;
	BossMoveFrom = GetActorLocation();
	bBossLandPicked = false;
	const FVector Away = -BossFlat(ToArin);
	const float Side = FMath::RandBool() ? 1.f : -1.f;
	const FVector Across = FVector(-Away.Y, Away.X, 0.f) * Side;
	KindAttack = NAME_None;
	bLunge = false;
	// rule 1: his leap and his grab are written into the book like any blow (LGFoeMind.cpp)
	const float LeapTell = Kind == ELGFoeKind::Mardun ? LGCore::MardunFight::LeapTell : BMv::LeapTell;
	BossMoveWait = M == BMv::EMove::Grab ? MindClaim((BMv::GrabTell + BMv::GrabLunge) / MindClock()) * MindClock() : M == BMv::EMove::LeapSmash ? MindClaim((LeapTell + BMv::LeapAir) / MindClock()) * MindClock() : 0.f;
	// (and the rest after it is a red blow's: it was measured by whatever he had swung before)
	if (M == BMv::EMove::Grab || M == BMv::EMove::LeapSmash)
	{
		LastBlow = M == BMv::EMove::Grab ? LGCore::FoeBrain::EBlow::Grab : LGCore::FoeBrain::EBlow::Leap;
		bRedBlow = true;
		bStringBlow = bBlowLanded = bFlashed = false;
	}
	switch (M)
	{
	case BMv::EMove::Dodge:
		Shove((Away * 0.6f + Across).GetSafeNormal2D(), 7.f);
		EvadeLeft = 0.45f;
		// (a sidestep, LGFoeBody.cpp; no boss's body has a Foe_Dodge, and it was drawn as if he had been struck)
		if (!ShowPose(LGCore::FoePose::EMoment::Dodge, 0.5f / MindClock()) && LGAnim::Play(this, TEXT("Foe_Dodge"), 0.5f) <= 0.f) LGAnim::Play(this, Side > 0.f ? TEXT("Foe_Hit_Right") : TEXT("Foe_Hit_Left"), 0.45f);
		LGAudio::Event(this, TEXT("roll"), GetActorLocation(), 1.f, TEXT("boss dodge"));
		break;
	case BMv::EMove::Reposition:
	{
		BossMoveTo = BossOpenGround(7.f);
		const FVector D = BossMoveTo - GetActorLocation();
		EvadeLeft = 0.7f;
		if (D.Size2D() > 250.f)
		{
			// a leap to open ground: an arc over 0.6 s
			const float T = 0.6f, G = -GetWorld()->GetGravityZ() * GetCharacterMovement()->GravityScale;
			LaunchCharacter(FVector(D.X / T, D.Y / T, 0.5f * G * T + FMath::Max(0.f, D.Z) / T), true, true);
			if (!ShowPose(LGCore::FoePose::EMoment::Dodge, T / MindClock())) LGAnim::Play(this, TEXT("Foe_Heavy"), 0.6f); // (it was a swing at nobody)
		}
		else { Shove(-BossFlat(ToArin), 6.f); ShowPose(LGCore::FoePose::EMoment::Dodge, 0.35f / MindClock()); } // (no open ground in reach: a hard backstep; it had no clip at all)
		LGAudio::Event(this, TEXT("jump"), GetActorLocation(), 1.f, TEXT("boss reposition"));
		break;
	}
	case BMv::EMove::Grab:
		LGAudio::Event(this, TEXT("foe.tell_heavy"), GetActorLocation(), 1.f, TEXT("boss grab tell"));
		// (he reaches for him, LGFoeBody.cpp; it was his stance with a blue glow)
		if (!ShowPose(LGCore::FoePose::EMoment::Reach, (BMv::GrabTell + BossMoveWait) / MindClock())) LGAnim::Play(this, TEXT("Foe_Ready"), BMv::GrabTell + BossMoveWait);
		// (r2: his grab was a third of what downed the average thumb, avg-after-7, and nothing said how to beat it)
		// (rule 2: red, as every blow that has to be rolled. Blue is the link in his chest, to hook)
		if (Kind == ELGFoeKind::Mardun && MardunFightOn()) MardunCue(32, Rule(LGCore::FoeBrain::Tells) ? TEXT("He glows red to grab you: roll away") : TEXT("He glows blue to grab you: roll away"));
		break;
	case BMv::EMove::Vanish:
		if (Rule(LGCore::FoeBrain::Rush)) StartRush(); // rule 5: he does not vanish, he rushes round Arin in sight
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("veyrFlame"), GetActorLocation(), GetActorRotation(), 0.8f, 1.2f);
		LGAudio::Event(this, TEXT("spin"), GetActorLocation(), 1.f, TEXT("boss vanish"));
		if (!bRushing) LGAnim::Play(this, TEXT("Foe_Heavy"), BMv::VanishFade);
		break;
	case BMv::EMove::Burst:
		// Mardun's answer to a beating: he plants, the ring of ice shows its reach, and it bursts off him
		// (a kind attack from here on: LGFoes.cpp TickKind shows the ring, TickKindStrike lands it)
		KindAttack = TEXT("burst");
		WindupDuration = LGCore::MardunFight::BurstTell;
		SetState(ELGFoeState::Windup, WindupDuration);
		AttackTime = 0.f;
		bHit = false;
		PlaySwing(TEXT("Foe_Heavy"), LGCore::MardunFight::BurstTell + 0.6f);
		LGAudio::Event(this, TEXT("foe.tell_heavy"), GetActorLocation(), 1.f, TEXT("boss burst tell"));
		break;
	case BMv::EMove::LeapSmash:
		if (const ALGCharacter* A = Arin()) BossMoveTo = A->GetActorLocation() - FVector(0, 0, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		LGAudio::Event(this, TEXT("foe.tell_heavy"), GetActorLocation(), 1.f, TEXT("boss leap tell"));
		PlaySwing(TEXT("Foe_Heavy"), LeapTell + BossMoveWait + 0.3f, (LeapTell + BossMoveWait + BMv::LeapAir) / MindClock()); // (the weapon comes down as he does)
		break;
	default:
		break;
	}
	UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s %s phase=%d dist=%.1f t=%.2f"), *LookKey(), UTF8_TO_TCHAR(BMv::Name(M)), BossMovesState.Phase, ToArin.Size() / 100.f, GetWorld()->GetTimeSeconds());
	if (M == BMv::EMove::Burst) { BossMove = BMv::EMove::None; BossMoveT = 0.f; } // (no move of its own to run: the wind-up is his)
}

bool ALGEnemy::TickBossMoves(float Dt, float Dist, const FVector& ToArin)
{
	if (!IsBoss() || bDummy || IsDead() || CVarBossMoves.GetValueOnGameThread() == 0) return false;
	ALGCharacter* A = Arin();
	if (!A) return false;
	if (!bBossProfileSet)
	{
		bBossProfileSet = true;
		BossProfile = BMv::ProfileFor(TCHAR_TO_UTF8(*LookKey()));
		if (Kind == ELGFoeKind::Mardun && !MardunFightOn()) BossProfile = BMv::Profile{}; // (lg.MardunFight 0: his 1.0.48 moves)
		// 1.0.50: State::PowerReady (4) was meant as seconds of the fight and is compared with the world's clock, which is long
		// past it: every boss makes his first power move on his first frame. Mended for Veyr; the others have to be measured first
		if (Kind == ELGFoeKind::Veyr && VeyrFairOn()) BossMovesState.PowerReady = GetWorld()->GetTimeSeconds() + LGCore::VeyrFight::FirstLeap(LGHelp::For(this));
		// (and no swing begins at once: a player back from his defeat runs straight at him and was struck after 1.7 s)
		if (Kind == ELGFoeKind::Veyr && VeyrFair(this))
			if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(LGCore::VeyrFight::FirstSwing);
		// (clip1: M_LanternGlow takes no colour, so its marks drew pale blue-white on the snow, and MI_EnvCloth's
		// Tint drew them near black; the cooked M_Ember glows the colour it is given)
		// the ring's marks made now, at the fight's start, never mid-move
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Ember.M_Ember"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		// (rules 4 and 5: every boss that marks its blows on the ground)
		if ((BossProfile.bLeap || BossProfile.bBurst || ((Rule(LGCore::FoeBrain::Distance) || Rule(LGCore::FoeBrain::Rush)) && Kind != ELGFoeKind::Veyr && Kind != ELGFoeKind::Thornwarden)) && Cube && Mat)
			for (int32 K = 0; K < BossRingMarks; ++K)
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
				if (!BossRingMid) BossRingMid = C->CreateDynamicMaterialInstance(0, Mat); else C->SetMaterial(0, BossRingMid);
				C->SetVisibility(false);
				LGFilm::GroundMark(C);
				BossRing.Add(C);
			}
		UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s profile leap=%d grab=%d vanish=%d first=%s"), *LookKey(), BossProfile.bLeap, BossProfile.bGrab, BossProfile.bVanish, UTF8_TO_TCHAR(BMv::Name(BossProfile.First)));
		// (LGCore/LGThornFight.h): what its blows land for on this Arin, after the mode and the chapter's caps
		if (Kind == ELGFoeKind::Thornwarden && !bThornCapsLogged)
		{
			using TF = LGCore::ThornFight;
			bThornCapsLogged = true;
			const float Max = A->GetHealth() ? A->GetHealth()->GetMaxHealth() : 100.f;
			const float Slam = CurveBlow(this, this, TF::SlamDamage, true, Max), Sweep = CurveBlow(this, this, TF::SweepDamage, false, Max), Thorns = CurveBlow(this, this, TF::ThornsDamage, true, Max), Grab = CurveBlow(this, this, TF::GrabDamage, true, Max);
			const float Most = FMath::Max(FMath::Max(Slam, Sweep), FMath::Max(Thorns, Grab));
			UE_LOG(LogLastGod, Log, TEXT("ThornFight: caps: Arin's maximum health %.0f; its blows land slam %.0f, sweep %.0f, thorns %.0f, grab %.0f (%d hits from full health); wind-ups at least %.2f s, tail %.1f s, %.0f%% a pull, regrow %.0f/s"),
				Max, Slam, Sweep, Thorns, Grab, TF::HitsToKill(Max, Most), TF::MinTell, TF::TailOpenS, TF::UnravelShare * 100.f, TF::RegrowPerS);
			// (a defeat keeps the strands already torn: LGCore::ThornFight::Memory)
			const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
			const ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
			if (const int32 Torn = D ? D->ThornMemory.Torn : 0; Torn > 0 && Health && !IsDead())
			{
				ThornProbe.Unravels = Torn;
				Health->StandBackUp(TF::RiseHealth(Torn));
				const FString Line = UTF8_TO_TCHAR(TF::Hint(TF::EHint::StillTorn, Torn, 0).c_str());
				if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(Line, ULGProgressSubsystem::Ember, 2.6f);
				UE_LOG(LogLastGod, Log, TEXT("ThornFight: rises with %d of %d strands torn, health %.0f/%.0f"), Torn, TF::UnravelsToKill(), Health->GetHealth(), Health->GetMaxHealth());
			}
		}
	}
	const float Now = GetWorld()->GetTimeSeconds();
	// the phase's pace: everything he does, faster (his clips, his steps, his wind-ups)
	// (r2: the Drowned King keeps his own, a little quicker from half health; r1's 1.15 and 1.3 on top of the raiders' pace
	// left a quarter second between his blows)
	CustomTimeDilation = Kind == ELGFoeKind::Mardun && MardunFightOn() ? LGCore::MardunFight::TimeDilation(LGCore::MardunFight::PhaseFor(GetHealthFraction())) : BMv::SpeedScale(BMv::PhaseFor(GetHealthFraction()));
	if ((BossWallProbe -= Dt) <= 0.f) { BossWallProbe = 0.2f; bBossWall = BossWallBehind(); }
	{
		const bool bFreeNow = BossMove == BMv::EMove::None && (State == ELGFoeState::Chase || State == ELGFoeState::Idle || State == ELGFoeState::Recover || State == ELGFoeState::Stagger);
		// (in the air or gone he is in no corner)
		BossMovesState.Account(Dt, bBossWall && !bAir && !IsHidden() && !GetCharacterMovement()->IsFalling(), bFreeNow);
		// (the Thornwarden's fight clock with the boss moves' own, every tick: it had run only in TickKind, so
		// its grabs were off it and Tools/thornwarden_gate.py judged on a clock 15-19 s short)
		if (Kind == ELGFoeKind::Thornwarden) ThornProbe.FightS += Dt;
	}
	// beaten four times in a row: whatever he was starting (a tell, a recovery) gives way to the escape; a body in the air,
	// gone, or holding Arin is out of reach already
	if (bBossMustEscape)
	{
		bBossMustEscape = false;
		const bool bCommitted = (BossMove == BMv::EMove::LeapSmash && BossMoveStep >= 1) || BossMove == BMv::EMove::Vanish || (BossMove == BMv::EMove::Grab && BossMoveStep >= 2);
		if (BossMove != BMv::EMove::None && !bCommitted) EndBossMove();
	}
	static float GSummaryClock = 0.f;
	if ((GSummaryClock += Dt) > BossSummaryEvery) { GSummaryClock = 0.f; LogBossSummary(TEXT("running")); }

	if (BossMove != BMv::EMove::None)
	{
		BossMoveT += Dt;
		const float Lift = A->GetHeightAboveGround();
		switch (BossMove)
		{
		case BMv::EMove::Dodge:
			if (BossMoveT > 0.5f) EndBossMove();
			return BossMove != BMv::EMove::None;
		case BMv::EMove::Reposition:
			// (over when his movement stands him on a floor, LGCore::BossLand::Landed)
			if (LGCore::BossLand::Landed(BossMoveT, 0.3f, 1.4f, GetCharacterMovement()->IsFalling(), BossNoFloor()))
			{
				SetActorRotation(FRotator(0.f, ToArin.Rotation().Yaw, 0.f));
				LGSolid::PushOut(this, 3.f);
				EndBossMove();
			}
			return BossMove != BMv::EMove::None;
		case BMv::EMove::Grab:
		{
			SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, ToArin.Rotation().Yaw, 240.f * Dt), 0.f));
			if (BossMoveStep == 0)
			{
				const float U = FMath::Clamp(BossMoveT / (BMv::GrabTell + BossMoveWait), 0.f, 1.f);
				if (Rule(LGCore::FoeBrain::Tells)) MindMoveTell(BossMoveT, BMv::GrabTell + BossMoveWait, BMv::GrabLunge); // (rule 2, LGFoeMind.cpp)
				else SetTell(12.f * U * U, BossGrabBlue);
				if (BossMoveT >= BMv::GrabTell + BossMoveWait)
				{
					BossMoveStep = 1;
					BossMoveT = 0.f;
					bGrabRolled = false;
					PlaySwing(TEXT("Foe_Strike"), BMv::GrabLunge + 0.2f, BMv::GrabLunge / MindClock());
					LGAudio::Event(this, TEXT("swing.heavy"), GetActorLocation(), 1.f, TEXT("boss grab lunge"));
				}
			}
			else if (BossMoveStep == 1)
			{
				// (phone 168: the roll had to be live on the lunge's one last frame; for Mardun a roll anywhere in the lunge
				// beats it, and he stops tracking the rolling Arin)
				// (the Thornwarden's too; it caught the expert bot's rolls 10 times in 12 and that was its kill)
				if ((Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden) && A->IsEvading()) bGrabRolled = true;
				if (Dist > 1.6f && !bGrabRolled) Shove(ToArin, FMath::Min(9.f, (Dist - 1.2f) / BMv::GrabLunge));
				if (Rule(LGCore::FoeBrain::Tells)) MindMoveTell(BMv::GrabTell + BossMoveWait + BossMoveT, BMv::GrabTell + BossMoveWait, BMv::GrabLunge);
				if (BossMoveT >= BMv::GrabLunge)
				{
					SetTell(0.f, BossGrabBlue);
					MindCameDown();
					const float Reach = Dist - GetCapsuleComponent()->GetScaledCapsuleRadius() / 100.f;
					if (BMv::GrabCatches(Reach, A->IsEvading() || bGrabRolled, Lift))
					{
						++BossMovesState.C.GrabsCaught;
						A->BeSeized(this);
						// (rule 1: the others wait while he is lifted and lies)
						if (Rule(LGCore::FoeBrain::Turns)) if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->DelayAttacks(BMv::GrabLift + BMv::GrabDown);
						BossMoveStep = 2;
						BossMoveT = 0.f;
						PlaySwing(TEXT("Foe_Heavy"), BMv::GrabLift + 0.4f, BMv::GrabLift / MindClock()); // (it comes down as he throws him down)
						UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s grab caught t=%.2f"), *LookKey(), Now);
					}
					else
					{
						UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s grab missed (%s) t=%.2f"), *LookKey(), A->IsEvading() || bGrabRolled ? TEXT("rolled") : Lift >= 0.3f ? TEXT("jumped") : TEXT("out of reach"), Now);
						EndBossMove();
						SetState(ELGFoeState::Recover, Kind == ELGFoeKind::Mardun ? 1.6f : 1.f); // (a missed grab leaves him open; Mardun longer, r1049)
						ShowRest(true); // (LGFoeBody.cpp)
					}
				}
			}
			else if (BossMoveStep == 2)
			{
				// lifted in front of him, up to his chest
				const float U = FMath::Clamp(BossMoveT / BMv::GrabLift, 0.f, 1.f);
				// (in front of the body as it is drawn. On broken ground (lg.FeetGround) the body stands
				// under its capsule by the snap's drop, up to 60 cm, and the snap holds that drop from the catch to the slam,
				// LGMardunRuntime.cpp TickFeetSnap; Mardun and every boss off it as before)
				const FVector Front = GetActorLocation() + GetActorForwardVector() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 55.f) + FVector(0, 0, FeetGroundOn() ? BodyDropCm() : 0.f);
				const float Up = FMath::Sin(U * PI * 0.5f) * (120.f + 60.f * GetActorScale3D().Z);
				A->PlaceSeized(Front + FVector(0, 0, Up), (GetActorLocation() - Front).Rotation());
				if (BossMoveT >= BMv::GrabLift)
				{
					A->PlaceSeized(Front, (GetActorLocation() - Front).Rotation());
					// (r2: the Drowned King's grab hits for MardunFight::GrabDamage, counted with his blows)
					const bool bMardunR2 = Kind == ELGFoeKind::Mardun && MardunFightOn();
					const float HpWas = A->GetHealth()->GetHealth();
					// (MardunBlowScale: his last stand's blows, the grab with them; 1 at any other time)
					// (the Thornwarden's grab at LGCore::ThornFight::GrabDamage (ReceiveEnemyHit scales it by the mode), and a gap after it)
					const bool bThorn = Kind == ELGFoeKind::Thornwarden;
					A->SlamDown(this, bMardunR2 ? LGCore::MardunFight::GrabDamage * MardunBlowScale : bThorn ? LGCore::ThornFight::GrabDamage : BMv::GrabDamage, BMv::GrabDown);
					if (bMardunR2 && A->GetHealth()->GetHealth() < HpWas) { ++MardunProbe.ArinHits; MardunProbe.ArinDamage += HpWas - A->GetHealth()->GetHealth(); }
					if (bThorn)
					{
						++ThornProbe.Grabs;
						if (A->GetHealth()->GetHealth() < HpWas) { ++ThornProbe.ArinHits; ThornProbe.ArinDamage += HpWas - A->GetHealth()->GetHealth(); }
						Cooldown = FMath::Max(Cooldown, LGCore::ThornFight::AfterGrabGap);
						ThornAfterGrabLeft = LGCore::ThornFight::AfterGrabGap; // (its rage never cuts it: ThornFight::RageCooldown)
					}
					const FVector Feet = Front - FVector(0, 0, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
					if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					{
						FX->Spawn(TEXT("hitGround"), Feet, GetActorRotation(), 1.f, 1.3f);
						FX->Spawn(TEXT("crack"), Feet, GetActorRotation(), 0.8f, 1.f);
					}
					LGAudio::Event(this, TEXT("slam"), Feet, 1.f, TEXT("boss grab slam"));
					BossMoveStep = 3;
					BossMoveT = 0.f;
				}
			}
			else if (BossMoveT > 0.5f)
			{
				EndBossMove();
				NoteLanded(); // (this one found him, so he does not go down for it: he stands over him and roars, LGFoeBody.cpp)
				SetState(ELGFoeState::Recover, 0.8f);
				ShowRest();
			}
			return true;
		}
		case BMv::EMove::Vanish:
			if (bRushing) return TickRush(Dt);
			if (BossMoveStep == 0 && BossMoveT >= BMv::VanishFade)
			{
				// gone: where he comes back, behind Arin or at his side, on ground and clear of walls
				SetActorHiddenInGame(true);
				SetActorEnableCollision(false);
				const FVector Behind = -BossFlat(A->GetActorForwardVector());
				BossMoveTo = A->GetActorLocation() + Behind * BMv::VanishAtM * 100.f;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(LGBossVanish), false, this);
				Q.AddIgnoredActor(A);
				for (float Turn : { 0.f, 70.f, -70.f, 110.f, -110.f, 180.f })
				{
					const FVector Dir = Behind.RotateAngleAxis(Turn, FVector::UpVector);
					const FVector To = A->GetActorLocation() + Dir * BMv::VanishAtM * 100.f;
					FHitResult Hit, Ground;
					if (GetWorld()->LineTraceSingleByObjectType(Hit, A->GetActorLocation(), To, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
					if (!GetWorld()->LineTraceSingleByObjectType(Ground, To + FVector(0, 0, 200.f), To - FVector(0, 0, 400.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
					BossMoveTo = Ground.ImpactPoint + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f);
					break;
				}
				BossMoveStep = 1;
				BossMoveT = 0.f;
			}
			else if (BossMoveStep == 1)
			{
				// the cue: a flash and a sound where he will stand, CueBefore s ahead
				if (BossMoveT >= BMv::VanishGone - BMv::CueBefore && BossMoveStep == 1 && !bBossCued)
				{
					bBossCued = true;
					if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					{
						FX->Spawn(TEXT("veyrFlame"), BossMoveTo, FRotator::ZeroRotator, 1.f, 1.1f);
						FX->Spawn(TEXT("crack"), BossMoveTo - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator::ZeroRotator, 0.6f, 0.8f);
					}
					LGAudio::Event(this, TEXT("foe.tell_heavy"), BossMoveTo, 1.f, TEXT("boss vanish cue"));
					UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s vanish cue t=%.2f"), *LookKey(), Now);
				}
				if (BossMoveT >= BMv::VanishGone)
				{
					bBossCued = false;
					TeleportTo(BossMoveTo, FRotator(0.f, (A->GetActorLocation() - BossMoveTo).Rotation().Yaw, 0.f), false, false);
					SetActorHiddenInGame(false);
					SetActorEnableCollision(true);
					LGSolid::PushOut(this, 3.f);
					EndBossMove();
					// and he strikes at once from there
					bHeavy = true;
					SetTell(14.f, BossVanishPale);
					SetState(ELGFoeState::Windup, BMv::VanishStrike);
					LGAnim::Play(this, TEXT("Foe_Strike"), BMv::VanishStrike + 0.4f);
				}
			}
			return true;
		case BMv::EMove::LeapSmash:
		{
			if (BossMoveStep == 0)
			{
				// the tell: the red ring where he will land (it follows Arin for the first half, then holds)
				// (r2: the Drowned King's tell a little longer: he leaps at a runner from up to 18 m)
				const float Tell = (Kind == ELGFoeKind::Mardun ? LGCore::MardunFight::LeapTell : BMv::LeapTell) + BossMoveWait;
				if (BossMoveT < Tell * 0.5f) BossMoveTo = A->GetActorLocation() - FVector(0, 0, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				// (r2: at a runner he leaps where Arin will be when he lands, LGCore::MardunFight::LeapLead: the ring shows it, a
				// player who reads it turns or rolls out; one who only runs is caught. kite-after-1: 15 leaps at a runner all
				// landed 8 m behind him)
				if (Kind == ELGFoeKind::Mardun && MardunFightOn() && BossMoveT < Tell * 0.5f)
				{
					const LGCore::MardunFight::Lead2 Lead = LGCore::MardunFight::LeapLead(A->GetVelocity().X, A->GetVelocity().Y, Tell * 0.5f + BMv::LeapAir);
					BossMoveTo += FVector(Lead.X, Lead.Y, 0.f);
				}
				// when the ring stops following Arin it moves to the nearest spot his whole body stands on
				// (LGCore::BossLand; lg.BossLand 0: where it was), and holds there
				if (BossMoveT >= Tell * 0.5f && !bBossLandPicked)
				{
					bBossLandPicked = true;
					BossMoveTo = BossLandingFor(BossMoveTo);
				}
				ShowBossRing(BossMoveTo, BMv::ShockReachM, 0.5f + 0.5f * FMath::Sin(BossMoveT * 18.f));
				if (Rule(LGCore::FoeBrain::Tells)) MindMoveTell(BossMoveT, Tell, BMv::LeapAir); // (rule 2, LGFoeMind.cpp)
				SetActorRotation(FRotator(0.f, (BossMoveTo - GetActorLocation()).Rotation().Yaw, 0.f));
				if (BossMoveT >= Tell)
				{
					const FVector D = BossMoveTo + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) - GetActorLocation();
					const float T = BMv::LeapAir, G = -GetWorld()->GetGravityZ() * GetCharacterMovement()->GravityScale;
					LaunchCharacter(FVector(D.X / T, D.Y / T, 0.5f * G * T + D.Z / T), true, true);
					LGAudio::Event(this, TEXT("jump"), GetActorLocation(), 1.f, TEXT("boss leap"));
					BossMoveStep = 1;
					BossMoveT = 0.f;
				}
			}
			else if (BossMoveStep == 1)
			{
				ShowBossRing(BossMoveTo, BMv::ShockReachM, 1.f);
				if (const float Tell = (Kind == ELGFoeKind::Mardun ? LGCore::MardunFight::LeapTell : BMv::LeapTell) + BossMoveWait; Rule(LGCore::FoeBrain::Tells)) MindMoveTell(Tell + BossMoveT, Tell, BMv::LeapAir);
				// (the smash, the shock and the recovery come on the floor he comes down to; the probe counts the
				// wedged frames, LGCore::MardunFight::Probe::Wedge. LGCore::BossLand::Landed)
				if (LGCore::BossLand::Landed(BossMoveT, 0.25f, BMv::LeapAir + 0.8f, GetCharacterMovement()->IsFalling(), BossNoFloor()))
				{
					const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
					if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
					{
						FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 1.f, 1.8f);
						FX->Spawn(TEXT("hitGround"), Feet, GetActorRotation(), 1.f, 1.6f);
						FX->Spawn(TEXT("crack"), Feet, GetActorRotation(), 1.f, 1.4f);
					}
					LGAudio::Event(this, TEXT("slam"), Feet, 1.f, TEXT("boss leap smash"));
					MindCameDown();
					const float ArinM = FVector::Dist2D(A->GetActorLocation(), Feet) / 100.f;
					const bool bShockHit = BMv::ShockHits(ArinM, Lift) && !A->IsEvading();
					if (bShockHit) { ++BossMovesState.C.ShocksHit; if (Kind == ELGFoeKind::Mardun && MardunFightOn()) MardunHitArin(A, LGCore::MardunFight::LeapDamage, true); else A->ReceiveEnemyHit(this, BMv::ShockDamage, true); }
					UE_LOG(LogLastGod, Log, TEXT("BossMoves: %s shock %s (%.1f m, lift %.2f) t=%.2f"), *LookKey(), bShockHit ? TEXT("hit") : TEXT("missed"), ArinM, Lift, Now);
					LGSolid::PushOut(this, 3.f);
					EndBossMove();
					// (r2: the Drowned King lands heavy: a gap to hit him in)
					SetState(ELGFoeState::Recover, Kind == ELGFoeKind::Mardun && MardunFightOn() ? LGCore::MardunFight::LeapRecover : 0.9f);
					ShowRest(true); // (LGFoeBody.cpp)
				}
			}
			return true;
		}
		default:
			EndBossMove();
			return false;
		}
	}

	// the next move: free when chasing, standing or getting over a swing
	// (a new swing: the combo's move changes; a held string of swings is one long "attacking")
	const bool bArinAttacking = A->GetCombo() && A->GetCombo()->IsAttacking();
	const FName ArinMove = bArinAttacking ? A->GetCombo()->GetCurrentMoveId() : NAME_None;
	const bool bNewSwing = bArinAttacking && ArinMove != BossArinMove;
	BossArinMove = ArinMove;
	BMv::Input In;
	In.Dt = Dt;
	In.Now = Now;
	In.DistM = Dist;
	In.HealthFraction = GetHealthFraction();
	In.bFree = (State == ELGFoeState::Chase || State == ELGFoeState::Idle || State == ELGFoeState::Recover) && !bAir && !A->IsCinematic();
	In.bArinAttackStarts = bNewSwing;
	In.Roll = FMath::FRand();
	// (lg.BossSeen, LGCore/LGBossSeen.h): he is seen as his fight begins: no power move before his signature shot was
	// tried, and no vanish in the first seconds of one who has no such shot
	if (RiseLeft <= 0.f && SubmergeLeft <= 0.f && !A->IsCinematic()) FreePlayS += Dt;
	if (LGCore::BossSeen::HoldsMoves(BossSeenOn(), R37Scenes() && !SignatureMove().IsNone(), bSignatureTried, FreePlayS)) In.bFree = false;
	In.bNoVanish = LGCore::BossSeen::HoldsVanish(BossSeenOn(), SignatureClock > 0.f, FreePlayS);
	if (State == ELGFoeState::Down || State == ELGFoeState::Getup || State == ELGFoeState::Held || bAir) { In.bFree = false; if (BossMovesState.InRow < BMv::MaxHitsInRow) return false; }
	// r2: the Drowned King closes any distance first (the leap, the wave, the charge: LGMardunRuntime.cpp), chasing or standing
	if (Kind == ELGFoeKind::Mardun && MardunFightOn() && In.bFree && (State == ELGFoeState::Chase || State == ELGFoeState::Idle) && TickMardunPursuit(Dt, Dist, ToArin)) return true;
	In.bOpening = InOpening(); // (rule 3: nothing of his own cuts the rest after his blow)
	// 1.0.49: the Thornwarden's sagging stems hold still for the pull (its Stagger covers it; this is the belt). Decide still
	// runs: it clears a beating on the staggered body (returning before it left InRow at 4, and ALGEnemy::Tick
	// then ran only this, so the tail, its rage and its clock stood still until the tail was pulled)
	In.bHoldStill = Kind == ELGFoeKind::Thornwarden && IsExposed();
	const BMv::EMove M = BossMovesState.Decide(In, BossProfile);
	if (In.bHoldStill) return false;
	if (M != BMv::EMove::None)
	{
		if (State == ELGFoeState::Stagger || State == ELGFoeState::Recover) State = ELGFoeState::Chase;
		StartBossMove(M, ToArin);
		return true;
	}
	// between moves he circles at mid range, now one way, now the other, never planted
	if (BossProfile.bCircle && State == ELGFoeState::Chase && Dist > 2.5f && Dist < 7.f)
	{
		if ((BossCircleLeft -= Dt) < -FMath::FRandRange(2.5f, 4.5f)) { BossCircleLeft = FMath::FRandRange(0.8f, 1.6f); BossCircleSign = FMath::RandBool() ? 1.f : -1.f; }
		if (BossCircleLeft > 0.f)
		{
			const FVector In2 = BossFlat(ToArin);
			AddMovementInput(FVector(-In2.Y, In2.X, 0.f) * BossCircleSign * 0.8f + In2 * (Dist > 4.5f ? 0.4f : -0.2f), 1.f);
			SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, ToArin.Rotation().Yaw, 360.f * Dt), 0.f));
			return true;
		}
	}
	return false;
}

static TAutoConsoleVariable<int32> CVarBossSeen(TEXT("lg.BossSeen"), 1, TEXT("1.0.51: a boss stands in sight as his fight begins: no power move before his signature shot, no vanish in the first 3 s of one without it; 0: as 1.0.50, four of them vanish in the first frame"));
bool ALGEnemy::BossSeenOn() { return CVarBossSeen.GetValueOnGameThread() != 0; }

// ---------------- Arin's side of the grab ----------------
void ALGCharacter::BeSeized(ALGEnemy* By)
{
	if (Health->IsDead()) return;
	bSeized = true;
	Combo->Interrupt();
	Combo->ResetCombo();
	bGuard = false;
	DodgeLeft = 0.f;
	StaggerLeft = FMath::Max(StaggerLeft, 0.1f);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	LGAnim::Play(this, TEXT("hit_front"), 0.8f);
	CameraRig->AddTrauma(0.35f);
}

void ALGCharacter::PlaceSeized(const FVector& At, const FRotator& Facing, bool bHoldAir)
{
	if (!bSeized) return;
	// (held in a grip that reaches into a rock or the ground, he stays where he was rather than go into it, and he
	// hangs in his air pose rather than stand in the air)
	const FRotator Face(0.f, Facing.Yaw, 0.f);
	const FVector Was = GetActorLocation();
	LGSolid::Place(this, At, &Face, 60.f, &Was);
	if (bHoldAir) HoldAirPose(0.f);
}

void ALGCharacter::SlamDown(ALGEnemy* By, float Amount, float Down)
{
	if (!bSeized) return;
	bSeized = false;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (Amount > 0.f)
	{
		Immune = 0.f;
		ReceiveEnemyHit(By, Amount, true);
		if (Health->IsDead()) return;
		// down hard, then up again: the hard landing's crouch and rise, no control until it ends
		StaggerLeft = Down;
		Immune = Down + 0.4f;
		KnockVel = FVector::ZeroVector;
		LGAnim::Play(this, TEXT("jump_land_hard"), Down);
		CameraRig->AddTrauma(0.9f);
	}
}
