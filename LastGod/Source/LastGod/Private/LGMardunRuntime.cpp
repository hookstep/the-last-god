// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Drowned King's fight in the engine. LGCore/LGMardunFight.h holds its rules; here
// are the dive (his capsule on the ice, only the body sinking and rising), the prompted beatdown that ends him (Arin's own
// hammer blows, a lens on the two of them, a stop and a kick on every blow, the weaker blow when a prompt runs out), the
// ground every boss comes back onto, and the probe a bot fight logs (Tools/mardun_gate.py).
#include "LGEnemy.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAnimInstance.h"
#include "LGAudio.h"
#include "LGBossLook.h"
#include "LGCameraGuard.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"
#include "LGChapter.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGHUD.h"
#include "LGSave.h"
#include "LGSolid.h"
#include "LGTouch.h"
#include "LGTypes.h"
#include "LGCore/LGFeet.h"
#include "LGCore/LGLegs.h"
#include "LGCore/LGHem.h"
#include "LGCore/LGCamSteady.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "AnimationRuntime.h"
#include "TwoBoneIK.h"
#include "Engine/SkinnedAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

using MFt = LGCore::MardunFight;

namespace
{
	TAutoConsoleVariable<int32> CVarMardunResume(TEXT("lg.MardunResume"), 1, TEXT("1.0.49 combat r2: a fall against the Drowned King brings Arin back to him 15 points over where she left him, half his health at most once under half (0: whole again, as r1)"));
	// r2: how far down he was brought in this session's last attempts (the resume at half), and the cues already shown
	// (with Arin's falls to him and the seconds fought, for his last stand: LGCore::MardunFight::Memory)
	MFt::Memory GMardunMem;
	double GMardunSeen = -1e9;
	FString GMardunMap;
	int32 GMardunCues = 0;
	// (the hook's teaching, once a session: the hints shown and when the last was, the times PULL read HOOK)
	int32 GMardunHints = 0, GMardunHookPrompts = 0;
	double GMardunHintAt = -1e9;
	TAutoConsoleVariable<int32> CVarFeetSnap(TEXT("lg.FeetSnap"), 1, TEXT("1.0.49 combat: a boss's or giant's body comes down to the floor under its feet when its capsule rests on a lip or a slab over one flat floor (up to 30 cm, eased)"));
	TAutoConsoleVariable<int32> CVarBossPerch(TEXT("lg.BossPerch"), 1, TEXT("1.0.49 batch: the rim of a boss's or giant's capsule does not hold him up over a drop: he comes down off a rock's edge onto the floor under his feet, and a leap does not end on one (0: as before, he stands on it by the rim)"));
	TAutoConsoleVariable<int32> CVarFeetGround(TEXT("lg.FeetGround"), 1, TEXT("1.0.49 batch (feet2): on broken ground a boss's or giant's body comes down to the higher floor under its feet whatever the other foot is over (up to 60 cm, never a foot 15 cm into a rock's side), keeps its feet through a dodge or a grab, and a foot the clip lifts over higher ground is not read as in it; never so far that a knee or a shin goes into what is under him. 1: the Thornwarden (Veyr was on it too until b37: a body with no legs sank its hem into the higher ground), 2: every boss and giant but Mardun, 3: him too, 0: as before"));
	// each foot of a boss on its own ground (LGCore/LGLegs.h). 1: Mardun and the Thornwarden, the two with drawn legs
	// whose runs failed on it; 2: every boss and giant whose body draws legs (the s-sweeps and b29 read the others
	// 1.4-6.0 cm, one attempt of a later boss's excepted: they stay as they are until a sweep proves them on it); never
	// Veyr or a later boss, whose body draws none
	TAutoConsoleVariable<int32> CVarHemLift(TEXT("lg.HemLift"), 1, TEXT("1.0.49 veyrsink: a body that draws no legs (SKM_Hollow: Veyr, a later boss) is raised over what rises under its shroud's hem, or lowered, up to 45 cm, so the tatter over the highest ground is 5 cm into it past its clip's own pose at most and the rest of the hem not held up in the air; never by the foot bones it does not draw. 0: as before (the old snap)"));
	TAutoConsoleVariable<int32> CVarBossLegs(TEXT("lg.BossLegs"), 1, TEXT("1.0.49 gates-5 (bossik): each foot of a boss set on its own ground by its leg (the foot up to a quarter of the leg onto what rises under it, the knee folding; on the broken-ground rule the body comes down to the lower foot's ground), and the feet probe reads the placed feet. 1: Mardun and the Thornwarden, 2: every boss and giant whose body draws legs (not Veyr or a later boss: the Hollow body draws none), 0: as before"));
	TAutoConsoleVariable<int32> CVarFoeStrings(TEXT("lg.FoeStrings"), 1, TEXT("1.0.49 combat: the hammer carriers (Veyr, a later boss) swing in strings of 2-3 blows; 0: 1.0.48 (Veyr strings two only on his follow-up, a later boss never)"));
	TAutoConsoleVariable<int32> CVarMardunFight(TEXT("lg.MardunFight"), 1, TEXT("1.0.49: the Drowned King stands and fights (three phases, strings, the burst, a readable dive, no fleeing); 0 plays him as 1.0.48 (for the before / after)"));
	TAutoConsoleVariable<int32> CVarMardunFinish(TEXT("lg.MardunFinish"), 1, TEXT("1.0.49: the Drowned King ends in a prompted four-blow beatdown at a tenth of his health (0: he dies to any blow, as 1.0.48)"));
	TAutoConsoleVariable<int32> CVarQAMardunMiss(TEXT("lg.QAMardunMiss"), 1, TEXT("QA: in an automated run the bot lets this finisher prompt (0-3) run out, to show the weaker blow (-1: none)"));
	TAutoConsoleVariable<int32> CVarQAFeetProbe(TEXT("lg.QAFeetProbe"), 0, TEXT("QA: every boss and giant logs its feet against the floor (FeetProbe lines); Mardun's fight summary is logged in every automated run"));
	const FLinearColor MardunBlue(0.2f, 0.5f, 1.f);

	// what a boss stands on: whatever stops his body. A trace on his capsule's own channel with its own answers (other
	// bodies let through, as LGSolid's sweeps do): the level, and the arena's props that stop a body. Characters are
	// left out by the caller. by what stops him, no longer by object type. LGSolid::SolidifyProp makes a prop spawned
	// without collision WorldStatic and open to queries whether or not it stops a body, and a trace by object type does
	// not ask what a thing answers: it meets the tops of scenery he walks through (the glasswater's ice shards, wreck
	// timbers and planks: 49 of its 65 props are spawned without "collide" and are no water plane) and takes them for
	// his floor. This is from the code: no line of the runs names such a prop.
	bool FloorTrace(const UWorld* W, const ACharacter* Who, FHitResult& Hit, const FVector& From, const FVector& To, const FCollisionQueryParams& Q)
	{
		const UCapsuleComponent* Cap = Who->GetCapsuleComponent();
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		RP.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_Destructible, ECR_Ignore);
		return W->LineTraceSingleByChannel(Hit, From, To, Cap->GetCollisionObjectType(), Q, RP);
	}

	// (QA lines only) everything a trace can meet, by object type, as the feet were measured before: tells a prop he
	// walks through over the floor under a foot
	FCollisionObjectQueryParams AnyScenery()
	{
		FCollisionObjectQueryParams O(ECC_WorldStatic);
		O.AddObjectTypesToQuery(ECC_WorldDynamic);
		return O;
	}

	// a piece of scenery for a QA line: its actor, its component, its mesh, and what it is to a body
	FString SceneryName(const UPrimitiveComponent* C)
	{
		if (!C) return TEXT("-");
		const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C);
		const ECollisionEnabled::Type On = C->GetCollisionEnabled();
		return FString::Printf(TEXT("%s/%s [%s] (%s, %s, stops bodies %d)"), C->GetOwner() ? *C->GetOwner()->GetName() : TEXT("-"), *C->GetName(),
			SM && SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : TEXT("-"), *StaticEnum<ECollisionChannel>()->GetNameStringByValue(static_cast<int64>(C->GetCollisionObjectType())),
			On == ECollisionEnabled::NoCollision ? TEXT("no collision") : On == ECollisionEnabled::QueryOnly ? TEXT("query only") : TEXT("solid"),
			On != ECollisionEnabled::NoCollision && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block ? 1 : 0);
	}

	// a character's place on the ground at At (its capsule's bottom on the first floor surface under it)
	FVector GroundFor(const UWorld* W, const ACharacter* Who, const FVector& At, bool* bFound)
	{
		const float Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGGroundedAt), false, Who);
		for (TActorIterator<ACharacter> It(const_cast<UWorld*>(W)); It; ++It) Q.AddIgnoredActor(*It);
		FHitResult Hit;
		const bool bHit = FloorTrace(W, Who, Hit, At + FVector(0, 0, Half + 250.f), At - FVector(0, 0, Half + 600.f), Q);
		if (bFound) *bFound = bHit;
		return bHit ? FVector(At.X, At.Y, Hit.ImpactPoint.Z + Half + 2.f) : At;
	}
}

bool ALGEnemy::FoeStringsOn() { return CVarFoeStrings.GetValueOnGameThread() != 0; }

bool ALGEnemy::MardunFightOn() { return CVarMardunFight.GetValueOnGameThread() != 0; }
bool ALGEnemy::MardunFinishOn() { return MardunFightOn() && CVarMardunFinish.GetValueOnGameThread() != 0; }

// ---------------- the ground every boss comes back onto ----------------
FVector ALGEnemy::GroundedAt(const FVector& At, bool* bFound) const
{
	return GroundFor(GetWorld(), this, At, bFound);
}

float ALGEnemy::FloorSpreadCm(const FVector& At) const
{
	// the floor under his footprint: the centre and four points 0.7 of his radius out; the highest less the lowest
	const float R = GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.7f;
	float Lo = 1e9f, Hi = -1e9f;
	for (const FVector& Off : { FVector::ZeroVector, FVector(R, 0, 0), FVector(-R, 0, 0), FVector(0, R, 0), FVector(0, -R, 0) })
	{
		bool bFound = false;
		const FVector G = GroundedAt(At + Off, &bFound);
		if (!bFound) return 1e4f;
		Lo = FMath::Min(Lo, static_cast<float>(G.Z));
		Hi = FMath::Max(Hi, static_cast<float>(G.Z));
	}
	return Hi - Lo;
}

void ALGEnemy::SetGone(bool bHide)
{
	SetActorHiddenInGame(bHide);
	GetCapsuleComponent()->SetCollisionEnabled(bHide ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bHide) { Move->StopMovementImmediately(); Move->SetMovementMode(MOVE_None); }
	else if (Move->MovementMode == MOVE_None) Move->SetMovementMode(MOVE_Walking);
}

float ALGEnemy::BodyDropCm() const
{
	// the body's own drop under its capsule, in world cm (the snap, the dive's sink): the mesh's offset is in the actor's
	// scaled space (Mardun 2.35x), so it is read from where the body is, not from the offset
	const USkeletalMeshComponent* M = GetMesh();
	const USceneComponent* P = M ? M->GetAttachParent() : nullptr;
	if (!bMardunMeshBase || !P) return 0.f;
	return static_cast<float>(M->GetComponentLocation().Z - P->GetComponentTransform().TransformPosition(MardunMeshBase).Z);
}

bool ALGEnemy::FeetGroundOn() const
{
	// (lg.FeetGround 3 puts him on this one too, for a before / after.) (by default only the two bosses whose s4 lines
	// the rule was made from, Veyr in the village and the Thornwarden in the temple. the later bosses and the giants
	// have no FeetProbe line of their own yet, and the later bosses passed s4 on the rule before it; 2 puts them all on
	// it for the sweep that proves them)
	const int32 V = CVarFeetGround.GetValueOnGameThread();
	if (V >= 3) return true;
	if (V == 2) return Kind != ELGFoeKind::Mardun;
	// (the hem measured: on this rule Veyr's body came 38-52 cm down to the lower ground beside the Chapter I snow hill
	// and embankment, and the hem went 18-43 cm into the higher side past what his clips put under his sole; a later boss, the same
	// body on the capsule's own height, 0 cm in. A body without legs has no knee to fold over the higher ground: he stays
	// on his capsule, as she does)
	return V == 1 && Kind == ELGFoeKind::Thornwarden;
}

bool ALGEnemy::BossLegsOn() const
{
	// (the Hollow body, Veyr's and a later boss's, draws no legs: none of SKM_Hollow's vertices is weighted to thigh, calf or
	// foot, and its thigh, calf and foot bones are in no LOD's active bones; its lowest drawn point is the shroud's hem,
	// hung from the pelvis and the spine. Placing those bones moves nothing on screen, and a probe that read them placed
	// would pass a body it had not changed: they stay on lg.FeetGround's rule and its measure, whatever this says)
	if (Kind == ELGFoeKind::Veyr) return false;
	const int32 V = CVarBossLegs.GetValueOnGameThread();
	if (V <= 0 || !(V >= 2 ? IsBoss() || IsGiant() : Kind == ELGFoeKind::Mardun || Kind == ELGFoeKind::Thornwarden)) return false;
	// (nor a body whose own AnimBP already places its feet: the raider bodies' ABP_LastGodFoe is a ULGAnimInstance, the
	// giants' and a boss's v0.5 look with it; two placements would each take the other's for the clip)
	const USkeletalMeshComponent* M = GetMesh();
	return !(M && Cast<ULGAnimInstance>(M->GetAnimInstance()));
}

bool ALGEnemy::LegsBones() const
{
	// the leg bones of the body he wears now (thigh, calf, foot, left then right; each the next one's parent) and the
	// leg as the reference pose has it at a scale of 1: thigh and shin, and hip to ankle. Read once a body
	const USkeletalMeshComponent* M = GetMesh();
	const USkinnedAsset* Asset = M ? M->GetSkinnedAsset() : nullptr;
	if (!Asset) return false;
	if (LegsAsset.Get() != Asset)
	{
		LegsAsset = Asset;
		LegsLegCm = LegsStraightCm = 0.f;
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		static const TCHAR* Names[6] = { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") };
		bool bAll = true;
		for (int32 I = 0; I < 6; ++I) { LegsBone[I] = Ref.FindBoneIndex(FName(Names[I])); bAll = bAll && LegsBone[I] != INDEX_NONE; }
		for (int32 K = 0; bAll && K < 2; ++K) bAll = Ref.GetParentIndex(LegsBone[3 * K + 1]) == LegsBone[3 * K] && Ref.GetParentIndex(LegsBone[3 * K + 2]) == LegsBone[3 * K + 1];
		// (a body that draws no legs has none to place: bones that skin no vertex are in no LOD's active bones. SKM_Hollow's
		// LODs have 137, 125, 109, 73 and 31 active bones of 155, none of them a thigh, a calf or a foot)
		if (bAll)
			if (const FSkeletalMeshRenderData* RD = Asset->GetResourceForRendering())
				if (RD->LODRenderData.Num() > 0)
					for (int32 K = 0; K < 2; ++K) bAll = bAll && RD->LODRenderData[0].ActiveBoneIndices.Contains(static_cast<FBoneIndexType>(LegsBone[3 * K + 2]));
		if (bAll)
		{
			const FVector Hip = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, LegsBone[0]).GetLocation(), Knee = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, LegsBone[1]).GetLocation(),
				Ankle = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, LegsBone[2]).GetLocation();
			LegsLegCm = static_cast<float>(FVector::Dist(Hip, Knee) + FVector::Dist(Knee, Ankle));
			LegsStraightCm = static_cast<float>(FVector::Dist(Hip, Ankle));
		}
	}
	return LegsLegCm > 1.f;
}

float ALGEnemy::LegRoomCm(float Drop) const
{
	// Under each knee (calf_l, calf_r) and each shin's middle (the calf bone to the foot bone) a trace down, as a
	// foot's: the room is what is left over the top it meets, the leg's half-thickness kept, LGCore::Feet::ShinRoomCm
	FeetLegRoomCm = 1e9f;
	const USkeletalMeshComponent* M = GetMesh();
	static const FName Calf[2] = { TEXT("calf_l"), TEXT("calf_r") }, Foot[2] = { TEXT("foot_l"), TEXT("foot_r") };
	if (!M || !M->GetSkinnedAsset()) return FeetLegRoomCm;
	const FCollisionQueryParams& Q = FeetQuery();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector C = GetActorLocation();
	const float Base = static_cast<float>(C.Z - Half), Sole = Base + Drop;
	LGCore::Feet::Shin Legs[4];
	for (int32 K = 0; K < 2; ++K)
	{
		if (M->GetBoneIndex(Calf[K]) == INDEX_NONE || M->GetBoneIndex(Foot[K]) == INDEX_NONE) continue;
		const FVector Knee = M->GetBoneLocation(Calf[K]), Mid = 0.5 * (Knee + M->GetBoneLocation(Foot[K]));
		const FVector* Points[2] = { &Knee, &Mid };
		for (int32 J = 0; J < 2; ++J)
		{
			const FVector& P = *Points[J];
			FHitResult Hit;
			if (!FloorTrace(GetWorld(), this, Hit, FVector(P.X, P.Y, C.Z + Half), FVector(P.X, P.Y, C.Z - Half - 800.f), Q) || Hit.bStartPenetrating) continue;
			Legs[2 * K + J] = { true, Base - static_cast<float>(Hit.ImpactPoint.Z), static_cast<float>(P.Z) - Sole };
		}
	}
	FeetLegRoomCm = LGCore::Feet::ShinRoomCm(Legs, 4, LGCore::Feet::ShinClearCm(GetCapsuleComponent()->GetScaledCapsuleRadius()));
	return FeetLegRoomCm;
}

float ALGEnemy::FootAnkleCm() const
{
	// (the height a planted foot's bone stands over its sole, from the body's own reference pose, scaled as it is
	// drawn. A pose that does not stand on its soles, or a body with no feet, reads 0: the lift between the feet alone)
	const USkeletalMeshComponent* M = GetMesh();
	const USkinnedAsset* Asset = M ? M->GetSkinnedAsset() : nullptr;
	if (!Asset) return 0.f;
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	float Lo = 1e9f;
	for (const TCHAR* Name : { TEXT("foot_l"), TEXT("foot_r") })
	{
		const int32 I = Ref.FindBoneIndex(FName(Name));
		if (I == INDEX_NONE) return 0.f;
		Lo = FMath::Min(Lo, static_cast<float>(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I).GetLocation().Z * M->GetComponentScale().Z));
	}
	return Lo >= 3.f && Lo <= 0.5f * GetCapsuleComponent()->GetScaledCapsuleHalfHeight() ? Lo : 0.f;
}

const FCollisionQueryParams& ALGEnemy::FeetQuery() const
{
	// the characters left out of the feet traces, gathered once a second rather than every frame (the probe cost 27-49 us
	// a frame on the Mac with the gathering in it); a character spawned since is a Pawn and the trace does not see it
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - FeetQueryAt > 1.0 || Now < FeetQueryAt)
	{
		FeetQueryCache = FCollisionQueryParams(SCENE_QUERY_STAT(LGFootProbe), false, this);
		for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) FeetQueryCache.AddIgnoredActor(*It);
		FeetQueryAt = Now;
	}
	return FeetQueryCache;
}

bool ALGEnemy::PlantedFootCm(float& Planted, bool& bNoFloor, float* Spread, float* Bare) const
{
	const USkeletalMeshComponent* M = GetMesh();
	static const FName Feet[2] = { TEXT("foot_l"), TEXT("foot_r") };
	if (!M || !M->GetSkinnedAsset() || M->GetBoneIndex(Feet[0]) == INDEX_NONE || M->GetBoneIndex(Feet[1]) == INDEX_NONE) return false;
	const FCollisionQueryParams& Q = FeetQuery();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector C = GetActorLocation();
	// the sole: the capsule's foot with the body's own drop. A stride's lifted foot is the clip's, not a float, so the
	// feet say only where to look for the floor
	const float Sole = static_cast<float>(C.Z - Half) + BodyDropCm();
	// the planted foot stands over the higher floor: a foot over a dip is not off the ground. A floor more than
	// FootPropCm over the sole is a prop the foot clips at its edge, not one the body stands on; it counts only when
	// every foot is over one (sunk). a face over the sole that is too steep to stand on is the side of what is beside
	// him, not his floor (LGCore::Feet::KindOf and Planted hold the rule)
	static_assert(FootPropCm == LGCore::Feet::PropCm, "one height for a prop beside him");
	const float WalkableZ = GetCharacterMovement() ? GetCharacterMovement()->GetWalkableFloorZ() : 0.71f;
	LGCore::Feet::Foot Seen[2];
	for (int32 K = 0; K < 2; ++K)
	{
		FootSeen[K] = FFootSeen();
		const FVector F = M->GetBoneLocation(Feet[K]);
		FootSeen[K].At = F;
		FHitResult Hit;
		// (from his hips: a body sunk into the ice still finds the ice over its feet, not the lake bed under it)
		if (!FloorTrace(GetWorld(), this, Hit, FVector(F.X, F.Y, C.Z + Half), FVector(F.X, F.Y, C.Z - Half - 800.f), Q) || Hit.bStartPenetrating) continue;
		Seen[K].bHit = true;
		FootSeen[K].bHit = true;
		Seen[K].GapCm = Sole - static_cast<float>(Hit.ImpactPoint.Z);
		Seen[K].NormalZ = static_cast<float>(Hit.ImpactNormal.Z);
		// (kept for the probe's lines: what was under each foot, how steep, and the foot bone's own height over it, which
		// tells a lifted foot from one that is in it)
		FootSeen[K].On = Hit.GetComponent();
		FootSeen[K].GapCm = Seen[K].GapCm;
		FootSeen[K].NormalZ = Seen[K].NormalZ;
		FootSeen[K].BoneOverCm = static_cast<float>(F.Z - Hit.ImpactPoint.Z);
		FootSeen[K].Kind = static_cast<uint8>(LGCore::Feet::KindOf(Seen[K], WalkableZ));
	}
	// (lg.BossLegs): the bones read here are the placed ones (ALGEnemy::PlaceLegs set them as the
	// pose was finished). The clip's own heights, which say what the clip lifts, are those less the rise the pose took
	const bool bLegs = BossLegsOn();
	const float LegsUp[2] = { bLegs ? LegsUpCm[0] : 0.f, bLegs ? LegsUpCm[1] : 0.f };
	float BoneOverSole[2] = { static_cast<float>(FootSeen[0].At.Z) - Sole - LegsUp[0], static_cast<float>(FootSeen[1].At.Z) - Sole - LegsUp[1] };
	if (FeetGroundOn())
	{
		LGCore::Feet::Lift(Seen, BoneOverSole, FootAnkleCm(), 2);
		for (int32 K = 0; K < 2; ++K) { FootSeen[K].LiftCm = Seen[K].LiftCm; FootSeen[K].PoseCm = Seen[K].PoseCm; }
	}
	// on the old rule Mardun's measure counts a stride's lift too, the stricter way (LGCore::Feet::StrideLift: no hop,
	// a heel's 15 cm not a lift). His burst's tell lifts foot_l 40-57 cm over foot_r, and over a heaved slab's skirt
	// the measure read it in the slab by the slab's whole rise. Bare: the measure with no pose, which the old rule's
	// snap reads, as b13 proved it. The lift never takes away the floor the bare measure found
	// (LGCore::Feet::StrideKeepsFloor), so the snap's early return and the probe's floor stay as they were
	const bool bStride = !FeetGroundOn() && Kind == ELGFoeKind::Mardun;
	const LGCore::Feet::Measure Mb = LGCore::Feet::Planted(Seen, 2, WalkableZ);
	if (Bare) *Bare = Mb.PlantedCm;
	// (from here each foot is read at its own sole, the rise its leg took added to its gap
	// (LGCore::Legs::Placed). Bare and the spread above are of the grounds under the body as its capsule and its snap have
	// it, which is what the snap reads, as b13 proved it. Where a leg has set a foot up, both feet are read as the pose pass
	// set them on the last frame drawn, with its own traces (LegsSet): the same pose, the same place and the same body's
	// height as were shown, where the traces above are that pose under the capsule as it has moved since. Where no leg has
	// set a foot up, every number is as before, by the same traces)
	const bool bSet = bLegs && GFrameCounter - LegsSetAt <= 1 && (LegsSet[0].UpCm >= LGCore::Legs::SetCm || LegsSet[1].UpCm >= LGCore::Legs::SetCm);
	bFeetAsSet = bSet;
	if (bSet)
	{
		for (int32 K = 0; K < 2; ++K) { Seen[K] = { LegsSet[K].bHit, LegsSet[K].GapCm, LegsSet[K].NormalZ }; BoneOverSole[K] = LegsSet[K].ClipCm; }
		if (FeetGroundOn()) LGCore::Feet::Lift(Seen, BoneOverSole, FootAnkleCm(), 2);
	}
	if (bLegs)
		for (int32 K = 0; K < 2; ++K)
		{
			const float Up = bSet ? LegsSet[K].UpCm : LegsUp[K];
			FootSeen[K].UpCm = Up;
			FootSeen[K].LeftCm = Seen[K].GapCm + Up;
			Seen[K] = LGCore::Legs::Placed(Seen[K], Up, WalkableZ);
		}
	const LGCore::Feet::Measure Mp = bLegs ? LGCore::Feet::Planted(Seen, 2, WalkableZ) : Mb;
	if (bStride)
	{
		LGCore::Feet::Foot Lifted[2] = { Seen[0], Seen[1] };
		LGCore::Feet::StrideLift(Lifted, BoneOverSole, FootAnkleCm(), 2);
		if (LGCore::Feet::StrideKeepsFloor(Mp, LGCore::Feet::Planted(Lifted, 2, WalkableZ)))
			for (int32 K = 0; K < 2; ++K) { Seen[K] = Lifted[K]; FootSeen[K].LiftCm = Seen[K].LiftCm; }
	}
	const LGCore::Feet::Measure Ms = LGCore::Feet::Planted(Seen, 2, WalkableZ);
	bNoFloor = Ms.bNoFloor;
	Planted = Ms.PlantedCm;
	FootBy = Ms.By;
	if (Spread) *Spread = Ms.SpreadCm;
	if (Spread && bLegs) *Spread = Mb.SpreadCm; // (the old rule's snap asks whether the body stands over one flat floor: the grounds, not the placed feet)
	return true;
}

float ALGEnemy::FeetOverFloorCm(bool& bNoFloor) const
{
	// the floor under his feet (foot_l / foot_r), else under his capsule
	// (measured already this frame by the snap, with the snap's own move added)
	if (PlantedFrame == GFrameCounter) { bNoFloor = bPlantedNoFloor; return PlantedCached; }
	float Planted = 0.f;
	// (feet with no floor of their own, only the sides of what is beside him, leave it to the capsule)
	if (PlantedFootCm(Planted, bNoFloor) && !bNoFloor) return Planted;
	FootBy = -1;
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector C = GetActorLocation();
	const FCollisionQueryParams& Q = FeetQuery();
	FHitResult Hit;
	// (from his hips: a capsule sunk into the ice still finds the ice over its feet, not the lake bed under it)
	bNoFloor = !FloorTrace(GetWorld(), this, Hit, C + FVector(0, 0, Half), C - FVector(0, 0, Half + 800.f), Q);
	if (bNoFloor) return 0.f;
	// the body's own drop under the capsule (the dive's sink, the snap) counts with it
	return static_cast<float>(C.Z - Half - Hit.ImpactPoint.Z) + BodyDropCm();
}

FString ALGEnemy::FeetDetail() const
{
	// QA: where he is, what his capsule stands on and how far out from his axis it is held, and what is under each foot
	// (the last feet measure's own traces). Built only for a line that is logged
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const FFindFloorResult& F = Move->CurrentFloor;
	const FVector C = GetActorLocation();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Sole = static_cast<float>(C.Z - Half) + BodyDropCm();
	FString S = FString::Printf(TEXT("at (%.0f, %.0f, %.0f), the floor under him spread %.0f cm; body %.1f cm, mode %d, vz %.0f; stands on %s, %.1f cm, walkable %d, held %.0f cm out from his axis (radius %.0f, the rim holds him from %.0f out only within his step)"),
		C.X, C.Y, C.Z - Half, FloorSpreadCm(C), BodyDropCm(), static_cast<int32>(Move->MovementMode), GetVelocity().Z, *SceneryName(F.HitResult.GetComponent()), F.FloorDist, F.IsWalkableFloor() ? 1 : 0,
		F.bBlockingHit ? FVector::Dist2D(F.HitResult.ImpactPoint, C) : -1.0, Radius, LGCore::Feet::PerchRadiusCm(Radius));
	static const TCHAR* Names[2] = { TEXT("foot_l"), TEXT("foot_r") };
	for (int32 K = 0; K < 2; ++K)
	{
		const FFootSeen& Ft = FootSeen[K];
		if (!Ft.On.IsValid()) { S += FString::Printf(TEXT("; %s over nothing"), Names[K]); continue; }
		S += FString::Printf(TEXT("; %s%s %.1f cm %s %s, normal z %.2f, %s, the bone %.1f cm over it"), Names[K], K == FootBy ? TEXT(" (measured)") : TEXT(""), FMath::Abs(Ft.GapCm), Ft.GapCm < 0.f ? TEXT("under") : TEXT("over"),
			*SceneryName(Ft.On.Get()), Ft.NormalZ, UTF8_TO_TCHAR(LGCore::Feet::KindName(static_cast<LGCore::Feet::EKind>(Ft.Kind))), Ft.BoneOverCm);
		// (what the pose does to this foot: lifted, which the measure takes off what rises under it; held low, which
		// the snap does not take the body down onto)
		if (Ft.LiftCm >= 0.5f) S += FString::Printf(TEXT(", lifted %.1f cm"), Ft.LiftCm);
		if (Ft.PoseCm <= -0.5f) S += FString::Printf(TEXT(", held %.1f cm low"), -Ft.PoseCm);
		// (the rise its leg took, and what that leaves between the foot's own sole and what is under it)
		if (Ft.UpCm >= LGCore::Legs::SetCm) S += FString::Printf(TEXT(", set %.1f cm up by its leg: %.1f cm %s it"), Ft.UpCm, FMath::Abs(Ft.LeftCm), Ft.LeftCm < 0.f ? TEXT("under") : TEXT("over"));
		// (and a thing he walks through over that floor, which the measure took for his floor before)
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(Ft.At.X, Ft.At.Y, C.Z + Half), FVector(Ft.At.X, Ft.At.Y, C.Z - Half - 800.f), AnyScenery(), FeetQuery()) && !Hit.bStartPenetrating && Hit.GetComponent() != Ft.On.Get())
			S += FString::Printf(TEXT(", through %s whose top is %.1f cm %s the sole"), *SceneryName(Hit.GetComponent()), FMath::Abs(Sole - Hit.ImpactPoint.Z), Sole < Hit.ImpactPoint.Z ? TEXT("over") : TEXT("under"));
	}
	if (FootBy < 0) S += TEXT("; no floor of their own under the feet: measured under his capsule");
	// (how far down his knees and shins allowed the body at the last snap, when they were traced)
	if (FeetLegRoomCm < 1e8f) S += FString::Printf(TEXT("; the legs allow %.1f cm down"), FeetLegRoomCm);
	return S;
}

// ---------------- the hem of a body that draws no legs ----------------
bool ALGEnemy::HemBones() const
{
	// (LGCore/LGHem.h): is this a body that draws no legs, with hem points known for its mesh. No legs: its skeleton
	// has foot_l and foot_r and neither is in any LOD's active bones (a LOD's active bones are the bones its sections
	// skin to and their parents, so a foot bone that skins no vertex, with nothing skinned under it, is in none:
	// SKM_Hollow's five LODs). By the mesh, not by the kind: a boss wearing a raider's body (the v0.5 look) has feet
	// and is measured by them. Read once a body
	const USkeletalMeshComponent* M = GetMesh();
	const USkinnedAsset* Asset = M ? M->GetSkinnedAsset() : nullptr;
	if (!Asset) return false;
	if (HemAsset.Get() != Asset)
	{
		HemAsset = Asset;
		HemBody = nullptr;
		bHemNoLegs = false;
		HemLods = 0;
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		const int32 Feet[2] = { Ref.FindBoneIndex(FName(TEXT("foot_l"))), Ref.FindBoneIndex(FName(TEXT("foot_r"))) };
		const FSkeletalMeshRenderData* RD = Asset->GetResourceForRendering();
		bool bDrawn = Feet[0] == INDEX_NONE || Feet[1] == INDEX_NONE || !RD;
		for (int32 L = 0; !bDrawn && L < RD->LODRenderData.Num(); ++L)
		{
			// (a LOD with no active bones is one this build does not carry: it says nothing)
			const TArray<FBoneIndexType>& Active = RD->LODRenderData[L].ActiveBoneIndices;
			if (Active.Num() == 0) continue;
			++HemLods;
			bDrawn = Active.Contains(static_cast<FBoneIndexType>(Feet[0])) || Active.Contains(static_cast<FBoneIndexType>(Feet[1]));
		}
		bHemNoLegs = !bDrawn && HemLods > 0;
		if (bHemNoLegs)
			if (const LGCore::Hem::Body* B = LGCore::Hem::BodyFor(TCHAR_TO_UTF8(*Asset->GetName())))
			{
				bool bAll = B->N > 0 && B->N <= LGCore::Hem::MaxPoints;
				for (int32 I = 0; bAll && I < B->N; ++I)
				{
					HemBone[I] = Ref.FindBoneIndex(FName(UTF8_TO_TCHAR(B->Points[I].Bone)));
					HemLocalBone[I] = INDEX_NONE;
					bAll = HemBone[I] != INDEX_NONE;
				}
				if (bAll) HemBody = B;
			}
	}
	return HemBody != nullptr;
}

float ALGEnemy::HemRestCm() const
{
	// the lowest hem point over the sole in the body's reference pose, as it is drawn (Veyr 21.4 cm at 1.45, a later boss 18.4 at 1.25)
	return HemBody && GetMesh() ? LGCore::Hem::RestCm(*HemBody, static_cast<float>(GetMesh()->GetComponentScale().Z)) : 0.f;
}

void ALGEnemy::HemSee(LGCore::Hem::Measure& Out) const
{
	// Each hem point where the pose has it this frame: its vertex is weighted 1.0 to one bone, so it is that bone's
	// transform on the vertex's place in the reference pose (the same pose the feet measure reads its foot bones from: the
	// last one finished). A LOD that skins nothing to a tatter's last bone draws its vertices by the nearest bone up the
	// chain that it does skin to (its active bones), and so does this: read by the LOD he is drawn at. Under each point a
	// trace down from his hips among the things that stop his body, as under a foot (ALGEnemy::PlantedFootCm); the sole is
	// the capsule's foot with the body's own drop. With no pose yet (the first frame of a body) nothing is read
	Out = LGCore::Hem::Measure();
	const USkeletalMeshComponent* M = GetMesh();
	if (!HemBones() || !M || M->GetNumComponentSpaceTransforms() == 0) return;
	const FReferenceSkeleton& Ref = M->GetSkinnedAsset()->GetRefSkeleton();
	const FSkeletalMeshRenderData* RD = M->GetSkinnedAsset()->GetResourceForRendering();
	const int32 Lod = M->GetPredictedLODLevel();
	const TArray<FBoneIndexType>* Active = RD && RD->LODRenderData.IsValidIndex(Lod) && RD->LODRenderData[Lod].ActiveBoneIndices.Num() > 0 ? &RD->LODRenderData[Lod].ActiveBoneIndices : nullptr;
	const FCollisionQueryParams& Q = FeetQuery();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector C = GetActorLocation();
	const float Sole = static_cast<float>(C.Z - Half) + BodyDropCm();
	const float WalkableZ = GetCharacterMovement() ? GetCharacterMovement()->GetWalkableFloorZ() : 0.71f;
	LGCore::Hem::Seen Seen[LGCore::Hem::MaxPoints];
	for (int32 I = 0; I < HemBody->N; ++I)
	{
		int32 B = HemBone[I];
		while (B > 0 && Active && !Active->Contains(static_cast<FBoneIndexType>(B))) B = Ref.GetParentIndex(B);
		if (B < 0) B = 0;
		if (HemLocalBone[I] != B)
		{
			const LGCore::Hem::Point& P = HemBody->Points[I];
			HemLocal[I] = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, B).InverseTransformPosition(FVector(P.X, P.Y, P.Z));
			HemLocalBone[I] = B;
		}
		const FVector At = M->GetBoneTransform(B).TransformPosition(HemLocal[I]);
		HemSeen[I] = FHemSeen();
		HemSeen[I].Bone = B;
		Seen[I].OverSoleCm = static_cast<float>(At.Z) - Sole;
		FHitResult Hit;
		if (FloorTrace(GetWorld(), this, Hit, FVector(At.X, At.Y, C.Z + Half), FVector(At.X, At.Y, C.Z - Half - 800.f), Q) && !Hit.bStartPenetrating)
		{
			Seen[I].bHit = true;
			Seen[I].GroundCm = static_cast<float>(Hit.ImpactPoint.Z) - Sole;
			Seen[I].NormalZ = static_cast<float>(Hit.ImpactNormal.Z);
			HemSeen[I].On = Hit.GetComponent();
		}
		HemSeen[I].S = Seen[I];
		HemSeen[I].Kind = static_cast<uint8>(LGCore::Hem::KindOf(Seen[I], WalkableZ));
	}
	Out = LGCore::Hem::Read(Seen, HemBody->N, WalkableZ, HemRestCm());
	HemLiftWantCm = LGCore::Hem::LiftCm(Seen, HemBody->N, WalkableZ, BodyDropCm());
}

FString ALGEnemy::HemDetail(const LGCore::Hem::Measure& Hm) const
{
	// QA: where he is, and each hem point of the last measure: how far over or in the ground under it, what that is, how
	// steep, and where the pose itself has the point against his own sole plane. Built only for a line that is logged
	const FVector C = GetActorLocation();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const USkeletalMeshComponent* M = GetMesh();
	FString S = FString::Printf(TEXT("at (%.0f, %.0f, %.0f); body %.1f cm (hem lift wants %.1f); the pose's own %.1f cm under his sole at most"), C.X, C.Y, C.Z - Half, BodyDropCm(), HemLiftWantCm, Hm.PoseInCm);
	for (int32 I = 0; HemBody && I < HemBody->N; ++I)
	{
		const FHemSeen& Pt = HemSeen[I];
		const TCHAR* Mark = I == Hm.LowBy && I == Hm.InBy ? TEXT(" (lowest, deepest)") : I == Hm.LowBy ? TEXT(" (lowest)") : I == Hm.InBy ? TEXT(" (deepest)") : TEXT("");
		const FString Name = UTF8_TO_TCHAR(HemBody->Points[I].Bone);
		const FString Pose = FString::Printf(TEXT("the pose has it %.1f cm %s his sole"), FMath::Abs(Pt.S.OverSoleCm), Pt.S.OverSoleCm < 0.f ? TEXT("under") : TEXT("over"));
		if (!Pt.S.bHit) S += FString::Printf(TEXT("; %s over nothing, %s"), *Name, *Pose);
		else
		{
			const float Clear = LGCore::Hem::ClearCm(Pt.S);
			S += FString::Printf(TEXT("; %s%s %.1f cm %s %s, normal z %.2f, %s, %s"), *Name, Mark, FMath::Abs(Clear), Clear < 0.f ? TEXT("in") : TEXT("over"), *SceneryName(Pt.On.Get()), Pt.S.NormalZ,
				UTF8_TO_TCHAR(LGCore::Feet::KindName(static_cast<LGCore::Feet::EKind>(Pt.Kind))), *Pose);
		}
		// (a LOD that skins nothing to the tatter's own bone: the bone it was read from)
		if (M && Pt.Bone >= 0 && Pt.Bone != HemBone[I]) S += FString::Printf(TEXT(", read from %s"), *M->GetBoneName(Pt.Bone).ToString());
	}
	if (Hm.bNoGround) S += TEXT("; no ground of its own under the hem");
	return S;
}

// ---------------- his feet on the floor ----------------
void ALGEnemy::TickFeetSnap(float Dt)
{
	// a capsule rests on the highest point under it: on a lip or an arena slab between his feet both feet hung over the
	// ice (Mardun 17.6 cm by a heaved ice slab). The body comes down to the floor under his feet, up to FeetSnapMaxCm,
	// eased; never above where the capsule holds it
	if (!(IsBoss() || IsGiant())) return;
	// a capsule also rests on what touches only its rim. Mardun's is 2.16 m wide: after a leap it stood on the edge of
	// the shore rock StaticMeshActor_473, touched 74 cm out from his axis, and the whole of him stood in the air over
	// the ice beside it, far past what the snap brings down. The rim no longer holds a boss or a giant over a drop (the
	// movement's perch radius, LGCore::Feet::PerchThresholdCm): he has no floor there, comes down off the edge onto the
	// floor under his feet, and a leap does not land on one. What the rim may still hold (a lip within his step) the
	// snap brings down. The additional perch height (the engine's 40 cm) is only what the steepest slope he walks
	// needs, so he walks every slope he walked (LGCore::Feet::PerchSlopeRoomCm: Mardun 11.4 cm, a body under 85 cm in
	// radius none)
	if (UCharacterMovementComponent* Mv = GetCharacterMovement())
	{
		static_assert(LGCore::Feet::SnapMaxCm == FeetSnapMaxCm && LGCore::Feet::TolCm == MFt::FeetTolCm, "the rim's rule counts on the snap's reach and the gate's line");
		const bool bPerch = CVarBossPerch.GetValueOnGameThread() != 0;
		const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
		Mv->PerchRadiusThreshold = bPerch ? LGCore::Feet::PerchThresholdCm(Radius) : 0.f;
		Mv->PerchAdditionalHeight = bPerch ? LGCore::Feet::PerchSlopeRoomCm(Radius, Mv->GetWalkableFloorZ(), Mv->MaxStepHeight) : 40.f;
	}
	if (!CVarFeetSnap.GetValueOnGameThread()) { bLegsOn = false; return; }
	if (!bMardunMeshBase) { MardunMeshBase = GetMesh()->GetRelativeLocation(); bMardunMeshBase = true; }
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	// (on his feet only: a knocked-down, held or launched body is not measured by its feet)
	const bool bStanding = State == ELGFoeState::Idle || State == ELGFoeState::Chase || State == ELGFoeState::Windup || State == ELGFoeState::Strike
		|| State == ELGFoeState::Recover || State == ELGFoeState::Stagger;
	// (lg.FeetGround): a power move is his feet's too (none of them moves the body; LGBossMovesRuntime moves the
	// capsule only), and the snap keeps the body through it. Off the ground (a leap, off a hearth's edge) the body goes
	// back up to the capsule: game.log:4767, the Thornwarden's body 14 cm down in the air and a foot 27.7 cm in a fire
	// pit
	const bool bGround = FeetGroundOn();
	// but not while a grab holds Arin. From the catch on, LGBossMovesRuntime places him in front of the body, the
	// body's drop counted (BossMoveStep 2: the lift and the slam; 3: after it), so the body keeps the drop it had at
	// the catch and his hands do not move under the man they hold
	const bool bHolding = BossMove == LGCore::BossMoves::EMove::Grab && BossMoveStep >= 2;
	// (veyrsink: a shroud's hem rule keeps the body through a power move as FeetGround does. Off it, a dash left Veyr's
	// body 42.4 cm up where the rule had raised it over a rock, every tatter 56-99 cm over the terrain, the rule asking 2 cm)
	const bool bHemRule = CVarHemLift.GetValueOnGameThread() != 0 && HemBones();
	const bool bOwn = !IsDead() && !IsHidden() && bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()
		&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && (bGround || bHemRule || BossMove == LGCore::BossMoves::EMove::None) && !((bGround || bHemRule) && bHolding);
	const bool bMine = bOwn && Move && Move->IsMovingOnGround();
	const bool bAirOwn = bGround && bOwn && Move && !Move->IsMovingOnGround();
	// on the old rule a power move's frames were not the snap's, and the body left the ground with the drop it had
	// there and came down with it: off a heaved ice slab (the body eased 21.2 cm down) 14 m onto the flat lake ice, his
	// soles 19.0 cm in it on the landing frame. In the air of his own leap (the smash, the reposition) it goes back up
	// to its capsule, at the snap's speed up (LGCore::Feet::LeapAirBodyBack); on the ground the move's frames stay the
	// move's
	const bool bLeapMove = BossMove == LGCore::BossMoves::EMove::LeapSmash || BossMove == LGCore::BossMoves::EMove::Reposition;
	const bool bLeapAir = !IsDead() && !IsHidden() && bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()
		&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && Move && LGCore::Feet::LeapAirBodyBack(bGround, bLeapMove, Move->IsFalling());
	// each foot is set on its own ground by its leg (LGCore/LGLegs.h; ALGEnemy::PlaceLegs, as the body's pose is
	// finished) on every frame he stands on the ground on his feet, whoever has the body's height: a power move's
	// ground frames and a grab's hold too. Off the ground, lying, frozen, in the dive or the beatdown the legs go back
	// to the clip's
	bLegsOn = BossLegsOn() && !IsDead() && !IsHidden() && bStanding && Lie < 0.05f && FrozenLeft <= 0.f && !MardunDive.Active() && !MardunFinish.Active()
		&& RiseLeft <= 0.f && SubmergeLeft <= 0.f && Move && Move->IsMovingOnGround() && LegsBones();
	// (said afresh every frame: on a frame this is not reached, a scene, a hold, a corpse, the legs are the clip's. The body's
	// pose is to be finished after this tick, so the legs are set to the body's height as this frame's snap leaves it: his
	// mesh ticks after him from now on. Nothing in the engine or here ordered the two before; LegsLate counts the frames
	// on which the pose was finished first all the same, and the summary's legs line says how many)
	if (BossLegsOn() && !bLegsOrdered) { GetMesh()->AddTickPrerequisiteActor(this); bLegsOrdered = true; }
	if (bLegsOn && LegsPassAt == GFrameCounter) ++LegsLate;
	LegsSaidAt = GFrameCounter;
	if (!bMine && !bAirOwn && !bLeapAir)
	{
		// (another owns the body now: the freeze's shake, the dive, the beatdown, a corpse; take up from where it
		// leaves it) (a shroud's hem lift is up to LiftMaxCm either way; clamped to the old [-30, 0] here, a raised
		// body was taken up from 0 on the next frame the snap owned it, the hem dropping 20 cm for a frame after a
		// grab)
		FeetSnapCm = CVarHemLift.GetValueOnGameThread() != 0 && HemBones()
			? FMath::Clamp(BodyDropCm(), -LGCore::Hem::LiftMaxCm, LGCore::Hem::LiftMaxCm)
			: FMath::Clamp(BodyDropCm(), bGround ? -LGCore::Feet::GroundDownCm : -FeetSnapMaxCm, 0.f);
		return;
	}
	const double T0 = FPlatformTime::Seconds();
	float Planted = 0.f;
	bool bNoFloor = true;
	float Spread = 0.f;
	float Bare = 0.f; // (burstfeet: the measure with no pose; the old rule's snap reads it, the probe the measure)
	const float Drop = BodyDropCm();
	const bool bFeet = bMine && PlantedFootCm(Planted, bNoFloor, &Spread, &Bare);
	// (veyrsink, lg.HemLift): a shroud's body (no drawn legs: Veyr, a later boss) by its hem, never by the foot bones it
	// does not draw (LGCore::Hem::LiftCm): raised over what rises under the hem and lowered over what falls away under it (45 cm at most either way)
	const bool bHemBody = CVarHemLift.GetValueOnGameThread() != 0 && HemBones();
	// (a body with no foot bones is left as it is, as before; Mardun's rule acts only over a floor)
	if (!bHemBody && ((bMine && !bFeet) || (!bGround && bNoFloor && !bLeapAir))) { MardunProbe.CostS += FPlatformTime::Seconds() - T0; return; }
	float Want = 0.f;
	if (bHemBody)
	{
		LGCore::Hem::Measure Hm;
		HemSee(Hm);
		Want = bMine ? HemLiftWantCm : 0.f;
	}
	else if (!bGround)
	{
		// only over one floor: both feet over ice or flagstone within FeetAgreeCm, the capsule held up by a lip or a slab
		// between them. On broken ground (rocks under one foot, a dip under the other) the capsule's own height stands: the
		// snap there sank a foot into the next rock (veyr-after-2: 15-35 cm under in the village). (Mardun's rule, and every
		// boss's with lg.FeetGround 0)
		Want = Spread <= FeetAgreeCm ? -FMath::Clamp(Bare - FeetSnapCm, 0.f, FeetSnapMaxCm) : 0.f;
	}
	else if (bFeet && bLegsOn)
	{
		// From the grounds as they are under the feet (the body's drop out), not from the placed feet; the knees and
		// shins as below
		const float Sc = FMath::Max(0.01f, static_cast<float>(GetMesh()->GetComponentScale().Z));
		const LGCore::Legs::Reach Reach = LGCore::Legs::ReachOf(LegsLegCm * Sc, LegsStraightCm * Sc);
		LGCore::Legs::Ground Under[2];
		for (int32 K = 0; K < 2; ++K) Under[K] = { FootSeen[K].bHit, Drop - FootSeen[K].GapCm, FootSeen[K].LiftCm };
		Want = LGCore::Legs::PelvisCm(Under, 2, Reach);
		FeetLegRoomCm = 1e9f;
		if (Want < -1.f) Want = LGCore::Legs::PelvisCm(Under, 2, Reach, LegRoomCm(Drop));
	}
	else if (bFeet && !bNoFloor)
	{
		// the old rule left him there (the feet 10 cm apart in height, the floor past its 30). With no floor under his
		// feet (sides only) or none measured, back to the capsule
		LGCore::Feet::Foot Own[2];
		for (int32 K = 0; K < 2; ++K) Own[K] = { FootSeen[K].bHit, FootSeen[K].GapCm - Drop, FootSeen[K].NormalZ, FootSeen[K].LiftCm, FootSeen[K].PoseCm };
		Want = LGCore::Feet::GroundWantCm(Own, 2, Move->GetWalkableFloorZ());
		// (and never so far that a knee or a shin goes into what is under him, a rock held between his legs; the
		// legs are traced only when the body is to come down)
		FeetLegRoomCm = 1e9f;
		if (Want < -1.f) Want = LGCore::Feet::GroundWantCm(Own, 2, Move->GetWalkableFloorZ(), LegRoomCm(Drop));
	}
	if (bLeapAir) Want = 0.f; // (no feet measured in the air: back to the capsule)
	// 1.0.50 (LGFoeBody.cpp): down on one knee he keeps the height he stood at. Measured now, a knee on the ground reads as no
	// room under him, and a shroud swept aside by the bow as ground that rises: either would lift him off it
	if (bMine && Resting() && PosePlay.Clip) Want = FeetWantCm;
	else FeetWantCm = Want;
	const float Was = FeetSnapCm;
	// (up quicker than down: a foot is never left in the floor; on broken ground both at GroundEasePerS: at 8 the body
	// closed a quarter of the way a frame at 30 fps and trailed a chase over a rock)
	// (veyrsink: a shroud follows its hem's ground both ways at 20: at 8 down, Veyr off a rock kept 44 cm of its rise
	// while every tatter hung 65-94 cm over the terrain beside it)
	FeetSnapCm = FMath::FInterpTo(FeetSnapCm, Want, Dt, bHemBody ? 20.f : bGround ? LGCore::Feet::GroundEasePerS : (Want > FeetSnapCm ? 20.f : 8.f));
	const USceneComponent* P = GetMesh()->GetAttachParent();
	const double Scale = P ? FMath::Max(0.1, P->GetComponentScale().Z) : 1.0;
	GetMesh()->SetRelativeLocation(FVector(MardunMeshBase.X, MardunMeshBase.Y, MardunMeshBase.Z + FeetSnapCm / Scale));
	// the probe reads this frame's measure, the body's move just made included (none in the air, or with no floor under the
	// feet: the probe measures that itself)
	if (bFeet && !bNoFloor)
	{
		PlantedCached = Planted + (FeetSnapCm - Was);
		// (feet a leg has set are read as they were drawn, the body's height then in the reading already; and
		// where the body follows the legs' own rule its move is the legs' to take as this frame's pose is finished: the foot
		// on the higher ground stays on it while the body comes down. Mardun with no foot set up reads as before)
		if (bFeetAsSet || (bGround && bLegsOn)) PlantedCached = Planted;
		bPlantedNoFloor = false;
		PlantedFrame = GFrameCounter;
	}
	MardunProbe.CostS += FPlatformTime::Seconds() - T0; // (counted with the probe's own cost: probe_us in its summary)
}

// ---------------- his legs on their own ground ----------------
void ULGFoeMeshComponent::FinalizeBoneTransform()
{
	// the body's pose is whole here (the animation's own, or a skipped frame's blend of two) and
	// not yet shown: the buffer it was written to is about to become the one that is drawn, read and attached to. A boss's
	// legs are set in it, so the renderer, the parts on his bones and the feet probe all have the placed legs. (His AnimBPs,
	// ABP_Drowned, ABP_Briar and the rest, are plain AnimInstances with no native pose pass, and they stay as they are.)
	// Only when there is a new pose to show
	if (bNeedToFlipSpaceBaseBuffers)
		if (ALGEnemy* Foe = Cast<ALGEnemy>(GetOwner()))
			if (Foe->GetMesh() == this) Foe->PlaceLegs(GetEditableComponentSpaceTransforms());
	Super::FinalizeBoneTransform();
}

void ALGEnemy::PlaceLegs(TArray<FTransform>& Pose)
{
	// Each foot (foot_l, foot_r): the ground under it where the clip has it this frame, traced as the feet measure traces
	// it (what stops his body, from his hips down); how far that stands over the body's sole is how far up the foot bone
	// goes (LGCore::Legs::RiseWantCm: up to the leg's reach, never down), at once on the way up and eased on the way down
	// (Step); the thigh and the calf by two-bone IK, the knee kept in the plane the clip has it in (forward, the mesh's +Y,
	// when the clip's leg is straight); the foot keeps the clip's own turn. What hangs from the leg (twist bones, the ball
	// and toes, armour) goes with its parent. LegsUpCm: what the pose took, for the measure (ALGEnemy::PlantedFootCm)
	LegsUpCm[0] = LegsUpCm[1] = 0.f;
	LegsPassAt = GFrameCounter;
	// (on: the snap's tick said so this frame, or the frame before if this pose was finished ahead of it)
	const bool bOn = bLegsOn && GFrameCounter - LegsSaidAt <= 1;
	const bool bIdle = !bOn && LegsRiseCm[0] < 0.1f && LegsRiseCm[1] < 0.1f;
	UWorld* W = GetWorld();
	const USkeletalMeshComponent* M = GetMesh();
	if (bIdle || !W || !M || !LegsBones()) { LegsRiseCm[0] = LegsRiseCm[1] = 0.f; return; }
	const double T0 = FPlatformTime::Seconds();
	// (the boss's own clock: his pace by phase and a hit-stop's hold are in his time dilation, as in the snap's Dt)
	const double Now = W->GetTimeSeconds();
	const float Dt = static_cast<float>(FMath::Clamp(Now - LegsAt, 0.0, 0.1)) * CustomTimeDilation;
	LegsAt = Now;
	const float Sc = FMath::Max(0.01f, static_cast<float>(M->GetComponentScale().Z));
	const LGCore::Legs::Reach Reach = LGCore::Legs::ReachOf(LegsLegCm * Sc, LegsStraightCm * Sc);
	const FTransform& C2W = M->GetComponentTransform();
	const FVector UpCS = C2W.InverseTransformVectorNoScale(FVector::UpVector);
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector C = GetActorLocation();
	const float Base = static_cast<float>(C.Z - Half), Body = BodyDropCm();
	bool bSet = false;
	for (int32 K = 0; K < 2; ++K)
	{
		const int32 A = LegsBone[3 * K], B = LegsBone[3 * K + 1], F = LegsBone[3 * K + 2];
		LegsSet[K] = FLegSet();
		if (!Pose.IsValidIndex(A) || !Pose.IsValidIndex(B) || !Pose.IsValidIndex(F)) { LegsRiseCm[K] = 0.f; continue; }
		// (traced on every frame a foot is set up or let down again: what the probe reads of this frame is this trace)
		const FVector At = C2W.TransformPosition(Pose[F].GetLocation());
		LGCore::Legs::Ground Under;
		FHitResult Hit;
		if (FloorTrace(W, this, Hit, FVector(At.X, At.Y, C.Z + Half), FVector(At.X, At.Y, C.Z - Half - 800.f), FeetQuery()) && !Hit.bStartPenetrating)
		{
			Under = { true, static_cast<float>(Hit.ImpactPoint.Z) - Base, 0.f };
			LegsSet[K].bHit = true;
			LegsSet[K].GapCm = Base + Body - static_cast<float>(Hit.ImpactPoint.Z);
			LegsSet[K].NormalZ = static_cast<float>(Hit.ImpactNormal.Z);
		}
		LegsSet[K].ClipCm = static_cast<float>(At.Z) - (Base + Body);
		const float Want = bOn ? LGCore::Legs::RiseWantCm(Under, Reach, Body) : 0.f;
		LegsRiseCm[K] = LGCore::Legs::Step(LegsRiseCm[K], Want, Dt);
		FTransform TA = Pose[A], TB = Pose[B], TC = Pose[F];
		const FVector Hip = TA.GetLocation(), Knee = TB.GetLocation(), Ankle = TC.GetLocation();
		// (and no further than the knee folds from where this frame's clip already has it)
		const float Up = FMath::Min(LegsRiseCm[K], LGCore::Legs::FoldRoomCm(Sc * static_cast<float>(FVector::Dist(Hip, Ankle)), LegsLegCm * Sc));
		if (Up < 0.1f) continue;
		FVector Bend = Knee - 0.5 * (Hip + Ankle);
		if (Bend.SizeSquared() < 4.0) Bend = FVector(0.0, 1.0, 0.0);
		AnimationCore::SolveTwoBoneIK(TA, TB, TC, Knee + Bend.GetSafeNormal() * 40.0, Ankle + UpCS * (Up / Sc), false, 1.0, 1.0);
		TArray<int32, TInlineAllocator<24>> Moved;
		TArray<FTransform, TInlineAllocator<24>> Was;
		const auto Put = [&](int32 I, const FTransform& T) { Moved.Add(I); Was.Add(Pose[I]); Pose[I] = T; };
		Put(A, TA);
		const FReferenceSkeleton& Ref = M->GetSkinnedAsset()->GetRefSkeleton();
		const int32 Num = FMath::Min(Pose.Num(), Ref.GetNum());
		for (int32 I = A + 1; I < Num; ++I)
		{
			if (I == B) { Put(I, TB); continue; }
			if (I == F) { Put(I, TC); continue; }
			const int32 J = Moved.Find(Ref.GetParentIndex(I));
			if (J != INDEX_NONE) Put(I, Pose[I].GetRelativeTransform(Was[J]) * Pose[Moved[J]]);
		}
		LegsUpCm[K] = static_cast<float>(FVector::DotProduct(TC.GetLocation() - Ankle, UpCS)) * Sc;
		LegsSet[K].UpCm = LegsUpCm[K];
		LegsMostCm = FMath::Max(LegsMostCm, LegsUpCm[K]);
		bSet = true;
	}
	LegsSetAt = GFrameCounter;
	if (bSet) ++LegsFrames;
	MardunProbe.CostS += FPlatformTime::Seconds() - T0; // (counted with the probe's own cost: probe_us in its summary)
}

// ---------------- the probe ----------------
void ALGEnemy::TickMardunProbe(float Dt, float DistM)
{
	const bool bMardun = Kind == ELGFoeKind::Mardun;
	static const bool bAll = CVarQAFeetProbe.GetValueOnGameThread() != 0;
	if (!bMardun && !(bAll && (IsBoss() || IsGiant()))) return;
	// (a body is the corpse code's: it lowers him into the snow on purpose; the fight's probe ends at his death)
	if (IsDead()) return;
	if (!bMardunMeshBase) { MardunMeshBase = GetMesh()->GetRelativeLocation(); bMardunMeshBase = true; }
	// the reference pose's foot height the measure counts a hop by, once a fight (0: not read).
	// (burstfeet: Mardun's too: his measure counts a stride's lift, and the ankle keeps a foot held low from lending one)
	if (MardunProbe.Frames == 0 && (FeetGroundOn() || bMardun))
		UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s ankle %.1f cm (the reference pose's foot bones over its soles, drawn at %.2f)"), *LookKey(), FootAnkleCm(), GetMesh()->GetComponentScale().Z);
	// whether his legs are placed, and their reach, once a fight
	if (MardunProbe.Frames == 0 && CVarBossLegs.GetValueOnGameThread() != 0)
	{
		if (BossLegsOn() && LegsBones())
		{
			const float Sc = FMath::Max(0.01f, static_cast<float>(GetMesh()->GetComponentScale().Z));
			const LGCore::Legs::Reach Reach = LGCore::Legs::ReachOf(LegsLegCm * Sc, LegsStraightCm * Sc);
			const FString BodyRule = FeetGroundOn() ? FString::Printf(TEXT("down to the lower foot's ground, %.1f cm at most"), Reach.DownCm) : FString(TEXT("as the snap has it"));
			UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s legs placed (lg.BossLegs): each foot up to %.1f cm up onto its ground, the knee folding %.1f cm at most (leg %.1f cm); the body %s"), *LookKey(), Reach.UpCm, Reach.BendCm, LegsLegCm * Sc, *BodyRule);
		}
		else
		{
			const TCHAR* Why = BossLegsOn() ? TEXT("no drawn thigh, calf and foot on this body") : Kind == ELGFoeKind::Veyr ? TEXT("the body draws no legs") : TEXT("lg.BossLegs 1 leaves him out");
			UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s legs not placed (%s)"), *LookKey(), Why);
		}
	}
	// a body that draws no legs says so once a fight, and what is measured of it instead: the
	// hem's points and where the lines are (LGCore/LGHem.h). A body with feet says nothing here
	if (MardunProbe.Frames == 0 && bAll)
	{
		const bool bHem = HemBones();
		const FString MeshName = HemAsset.IsValid() ? HemAsset->GetName() : FString(TEXT("none"));
		if (bHem)
		{
			UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem measured (the body draws no legs: foot_l and foot_r in none of %d LODs' active bones): %d points of %s, the lowest %.1f cm over the sole in the reference pose, drawn at %.2f; a float over %.1f cm, a sink %.0f cm past the pose's own"),
				*LookKey(), HemLods, HemBody->N, *MeshName, HemRestCm(), GetMesh()->GetComponentScale().Z, LGCore::Hem::FloatCm(HemRestCm()), LGCore::Hem::TolCm);
		}
		else if (bHemNoLegs)
		{
			UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem not measured (the body draws no legs: foot_l and foot_r in none of %d LODs' active bones; LGCore/LGHem.h has no hem points for %s)"), *LookKey(), HemLods, *MeshName);
		}
	}
	const double T0 = FPlatformTime::Seconds();
	bool bNoFloor = false;
	const float Over = FeetOverFloorCm(bNoFloor);
	const bool bDive = RiseLeft > 0.f || MardunDive.Active() || (IsHidden() && SubmergeLeft > 0.f);
	const bool bLeap = BossMove == LGCore::BossMoves::EMove::Reposition || BossMove == LGCore::BossMoves::EMove::LeapSmash || BossMove == LGCore::BossMoves::EMove::Vanish;
	// (a knocked-down body lies on its back: its feet are off the floor by the clip, not by the capsule; counted with
	// the air, as the held body is.)
	const bool bLying = State == ELGFoeState::Down || State == ELGFoeState::Getup || Lie > 0.05f;
	const bool bInAir = bAir || GetCharacterMovement()->IsFalling() || bLeap || State == ELGFoeState::Held || bLying;
	static const TCHAR* States[] = { TEXT("idle"), TEXT("chase"), TEXT("windup"), TEXT("strike"), TEXT("recover"), TEXT("stagger"), TEXT("air"), TEXT("down"), TEXT("getup"), TEXT("finished"), TEXT("dead"), TEXT("held") };
	// (the moment is named only on a frame that can be the new worst: no string built on the others)
	const bool bNameIt = !bDive && !bInAir && !bNoFloor && FMath::Abs(Over) > MardunProbe.MaxOffCm;
	const FString What = !bNameIt ? FString() : FString::Printf(TEXT("%s%s%s@%.1fs"), States[FMath::Min<int32>(static_cast<int32>(State), 11)], KindAttack.IsNone() ? TEXT("") : *(TEXT("/") + KindAttack.ToString()),
		FrozenLeft > 0.f ? TEXT("/frozen") : TEXT(""), MardunProbe.FightS);
	MardunProbe.Frame(Dt, DistM, DistM <= MFt::NearM, Over, bNoFloor, bDive, bInAir, bNameIt ? std::string(TCHAR_TO_UTF8(*What)) : std::string());
	// the hem of a body that draws no legs, on the same frames as the feet. The float on the frames he stands on the
	// ground on his feet, the sink (what the ground adds past the pose's own) on every frame but the dive's; the first
	// five off frames logged, and the fight's highest, deepest and deepest as drawn kept for the summary
	// (LGCore::Hem::Probe) (not while he is out of sight, a vanish: nobody sees a hem then, and his capsule is wherever
	// the move has it)
	if (bAll && !IsHidden() && HemBones())
	{
		const double H0 = FPlatformTime::Seconds();
		LGCore::Hem::Measure Hm;
		HemSee(Hm);
		const float Float = LGCore::Hem::FloatCm(HemRestCm());
		// (off his feet for the float: the feet's air, and Arin's finisher on him, whose clips pose the whole body as they like)
		const bool bOffFeet = bInAir || State == ELGFoeState::Finished;
		const bool bJudged = !bDive && !Hm.bNoGround;
		const bool bHigh = bJudged && !bOffFeet && Hm.LowCm > HemProbe.MaxOverCm;
		const bool bOff = bJudged && !bOffFeet && (LGCore::Hem::Floats(Hm, Float) || LGCore::Hem::Sunk(Hm));
		const bool bLog = bOff && HemProbe.OffFrames < 5;
		FString Moment, Detail;
#if !NO_LOGGING
		// (a string is built only on a frame that is a new worst or one of the five logged)
		const bool bDeep = bJudged && Hm.GroundInCm > FMath::Max(HemDeepestCm, 0.5f * LGCore::Hem::TolCm), bDrawn = bJudged && Hm.DrawnInCm > FMath::Max(HemDrawnCm, 0.5f * LGCore::Hem::TolCm);
		if (bHigh || bDeep || bDrawn || bLog)
		{
			Moment = FString::Printf(TEXT("%s%s%s@%.1fs%s"), States[FMath::Min<int32>(static_cast<int32>(State), 11)], KindAttack.IsNone() ? TEXT("") : *(TEXT("/") + KindAttack.ToString()), FrozenLeft > 0.f ? TEXT("/frozen") : TEXT(""),
				MardunProbe.FightS, bOffFeet ? TEXT(", in the air") : TEXT(""));
			Detail = HemDetail(Hm);
		}
		if (bHigh && Hm.LowCm > HemRestCm() + 0.5f * LGCore::Hem::TolCm) { HemHighestCm = Hm.LowCm; HemHighest = FString::Printf(TEXT("%.1f cm over the ground (%s) %s"), Hm.LowCm, *Moment, *Detail); }
		if (bDeep) { HemDeepestCm = Hm.GroundInCm; HemDeepest = FString::Printf(TEXT("%.1f cm in the ground past the pose's own (%s) %s"), Hm.GroundInCm, *Moment, *Detail); }
		if (bDrawn) { HemDrawnCm = Hm.DrawnInCm; HemDrawn = FString::Printf(TEXT("%.1f cm in the ground as drawn (%s) %s"), Hm.DrawnInCm, *Moment, *Detail); }
#endif
		HemProbe.Frame(Hm, Float, bDive, bOffFeet, bHigh ? std::string(TCHAR_TO_UTF8(*Moment)) : std::string());
		if (bLog)
		{
			if (LGCore::Hem::Floats(Hm, Float)) { UE_LOG(LogLastGod, Warning, TEXT("FeetProbe: %s hem %.1f cm over the ground (%s) %s"), *LookKey(), Hm.LowCm, *Moment, *Detail); }
			else { UE_LOG(LogLastGod, Warning, TEXT("FeetProbe: %s hem %.1f cm in the ground past the pose's own (%s) %s"), *LookKey(), Hm.GroundInCm, *Moment, *Detail); }
		}
		MardunProbe.CostS += FPlatformTime::Seconds() - H0;
	}
	// a frame of a leap (the smash, the reposition) on which his movement walks on no floor: the engine's stuck landing
	// on an edge, which lg.BossLand keeps inside the leap until he is down. Counted with the air above, as every leap
	// frame is; counted on its own too, with how high it was, and its first three logged, so a run shows them
	// (leap_wedge_frames in the summary; the gate never fails on it)
	if ((BossMove == LGCore::BossMoves::EMove::Reposition || BossMove == LGCore::BossMoves::EMove::LeapSmash) && !bDive && BossWedged())
	{
		MardunProbe.Wedge(Over, bNoFloor);
		if (MardunProbe.WedgeFrames <= 3)
			UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s wedged in a leap %.1f cm %s the floor (wedged frame %d@%.1fs%s) %s"), *LookKey(), FMath::Abs(Over), Over < 0.f ? TEXT("under") : TEXT("over"),
				MardunProbe.WedgeFrames, MardunProbe.FightS, bNoFloor ? TEXT(", no floor under him") : TEXT(""), *FeetDetail());
	}
	// (Judged as Probe::Frame judges: off the floor on the ground, under it anywhere but the dive. A reading within
	// half the tolerance builds no line, and a build that logs nothing none.)
#if !NO_LOGGING
	auto LineNow = [&]() { return FString::Printf(TEXT("%.1f cm %s the floor (%s%s%s@%.1fs%s) %s"), FMath::Abs(Over), Over < 0.f ? TEXT("under") : TEXT("over"), States[FMath::Min<int32>(static_cast<int32>(State), 11)],
		KindAttack.IsNone() ? TEXT("") : *(TEXT("/") + KindAttack.ToString()), FrozenLeft > 0.f ? TEXT("/frozen") : TEXT(""), MardunProbe.FightS, bInAir ? TEXT(", in the air") : TEXT(""), *FeetDetail()); };
	if (!bDive && !bNoFloor)
	{
		const bool bHighest = !bInAir && Over > FMath::Max(FeetHighestCm, 0.5f * MFt::FeetTolCm), bDeepest = -Over > FMath::Max(FeetDeepestCm, 0.5f * MFt::FeetTolCm);
		if (bHighest || bDeepest)
		{
			const FString Line = LineNow();
			if (bHighest) { FeetHighestCm = Over; FeetHighest = Line; }
			else { FeetDeepestCm = -Over; FeetDeepest = Line; }
		}
	}
	// the worst runs of grounded frames off the floor, whatever the warnings below spent; the summary logs them. Every
	// boss and giant but Mardun, whose lines stay as b13 judged them
	if (!bMardun)
	{
		const int32 Slot = FeetRuns.Frame(FMath::Abs(Over), !bDive && !bInAir && !bNoFloor && FMath::Abs(Over) > LGCore::Feet::RunCm);
		if (Slot >= 0) FeetWorst[Slot] = LineNow();
	}
#endif
	MardunProbe.CostS += FPlatformTime::Seconds() - T0;
	// (the worst moments, as they happen: a grounded frame off by more than the tolerance, logged a few times)
	if (!bDive && !bInAir && !bNoFloor && FMath::Abs(Over) > MFt::FeetTolCm && MardunProbe.OffFrames <= 5)
	{
		// (what his movement stands on and how far out it holds him, against what is under each foot: tells a lip, a rim on
		// a rock's edge, a face beside him or a lift from a push apart)
		UE_LOG(LogLastGod, Warning, TEXT("FeetProbe: %s feet %.1f cm %s the floor (%s) %s"), *LookKey(), FMath::Abs(Over), Over < 0.f ? TEXT("under") : TEXT("over"), *What, *FeetDetail());
	}
}

void ALGEnemy::LogMardunSummary(const TCHAR* Why)
{
	// his death ends the fight's memory here (ALGEnemy::Die calls this; so does EndPlay for
	// a corpse). The line for it in TickMardunR2 has never run: ALGEnemy::Tick leaves at its corpse block before it calls
	// TickMardunR2, so the memory outlived him, and a Drowned King met again on this map within 15 minutes of a win rose
	// wounded (25% after a win at the beatdown's tenth) or, after one fall on the way to that win, on his last stand: 15%,
	// his blows at 0.6. The clock goes with it, so the next one is nobody's to remember and no fall is counted for him
	if (Kind == ELGFoeKind::Mardun && Health && Health->IsDead()) { GMardunMem.Forget(); GMardunSeen = -1e9; }
	if (bMardunSummaryLogged || MardunProbe.Frames == 0) return;
	bMardunSummaryLogged = true;
	MFt::Probe P = MardunProbe;
	P.Attacks += BossMovesState.C.Grabs; // (his grabs are attacks too)
	P.Bursts = BossMovesState.C.Bursts;
	P.Hooks = Hooks;
	P.Shown = MardunFinish.Shown;
	P.Landed = MardunFinish.Landed;
	P.Weak = MardunFinish.Weak;
	P.HpLeftPct = IsDead() ? 0.f : 100.f * GetHealthFraction();
	if (Kind == ELGFoeKind::Mardun)
	{
		const std::string S = MFt::Summary(TCHAR_TO_UTF8(*LookKey()), P);
		const std::string V = FCString::Strcmp(Why, TEXT("kite")) == 0 ? MFt::VerdictKite(P) : MFt::Verdict(P);
		UE_LOG(LogLastGod, Log, TEXT("%s (%s)"), UTF8_TO_TCHAR(S.c_str()), Why);
		UE_LOG(LogLastGod, Log, TEXT("MardunFight: verdict %s"), V.empty() ? TEXT("PASS") : UTF8_TO_TCHAR(V.c_str()));
	}
	else
		UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s summary frames=%d ground_frames=%d feet_max_off_cm=%.1f feet_max_below_cm=%.1f feet_off_frames=%d air_s=%.1f dive_s=%.1f worst=%s probe_us=%.1f leap_wedge_frames=%d leap_wedge_max_cm=%.1f (%s)"), *LookKey(), P.Frames, P.GroundFrames, P.MaxOffCm, P.MaxBelowCm, P.OffFrames, P.AirS, P.DiveS,
			P.MaxOffWhat.empty() ? TEXT("-") : UTF8_TO_TCHAR(P.MaxOffWhat.c_str()), P.Frames ? P.CostS / P.Frames * 1e6 : 0.0, P.WedgeFrames, P.WedgeMaxCm, Why);
	// (on how many frames a leg set a foot up, and the most it took)
	if (BossLegsOn()) { UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s legs set_frames=%d most_up_cm=%.1f late_frames=%d"), *LookKey(), LegsFrames, LegsMostCm, LegsLate); }
	// (the hem of a body that draws no legs, right after its feet's summary: Tools/mardun_gate.py --feet
	// judges such an attempt by this line and prints the feet's beside it, not judged. Then where the highest, the deepest
	// and the deepest as drawn were, as the feet's lines say it)
	if (HemProbe.Frames > 0)
	{
		UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem summary %s (%s)"), *LookKey(), UTF8_TO_TCHAR(LGCore::Hem::Counts(HemProbe, HemRestCm()).c_str()), Why);
		if (!HemHighest.IsEmpty()) { UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem highest %s"), *LookKey(), *HemHighest); }
		if (!HemDeepest.IsEmpty()) { UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem deepest %s"), *LookKey(), *HemDeepest); }
		if (!HemDrawn.IsEmpty()) { UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s hem drawn deepest %s"), *LookKey(), *HemDrawn); }
	}
	// (case 14): where the fight's highest and deepest feet readings were taken and what was under each foot
	// (Tools/mardun_gate.py prints them with its verdict)
	if (!FeetHighest.IsEmpty()) UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s highest %s"), *LookKey(), *FeetHighest);
	if (!FeetDeepest.IsEmpty()) UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s deepest %s"), *LookKey(), *FeetDeepest);
	// (and the fight's worst runs of frames off the floor, worst first, each with how many frames in a row it held more
	// than half the gate's line)
	int32 Order[LGCore::Feet::Runs::Keep];
	const int32 NRuns = FeetRuns.Worst(Order);
	for (int32 I = 0; I < NRuns; ++I)
		UE_LOG(LogLastGod, Log, TEXT("FeetProbe: %s worst %d/%d (%d frame(s) in a row over %.1f cm) %s"), *LookKey(), I + 1, NRuns, FeetRuns.Frames[Order[I]], LGCore::Feet::RunCm, *FeetWorst[Order[I]]);
}

// ---------------- r2: a duel that reads ----------------
int32 ALGEnemy::MardunDiff() const
{
	return LGCore::Difficulty::ToSave(ULGSaveSubsystem::Difficulty(this));
}

void ALGEnemy::MardunHitArin(ALGCharacter* A, float Amount, bool bUnblockable)
{
	if (!A || !A->GetHealth()) return;
	const float Was = A->GetHealth()->GetHealth();
	// (on his last stand his blows count MardunFight::LastStandBlows)
	A->ReceiveEnemyHit(this, Amount * MardunBlowScale, bUnblockable);
	const float Took = Was - A->GetHealth()->GetHealth();
	if (Took > 0.f) { ++MardunProbe.ArinHits; MardunProbe.ArinDamage += Took; }
}

void ALGEnemy::MardunCue(int32 Bit, const TCHAR* Line)
{
	// (once a session each: a retry does not tell him again)
	if (GMardunCues & Bit) return;
	GMardunCues |= Bit;
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(Line, Bit == 4 ? ULGProgressSubsystem::Amber : ULGProgressSubsystem::FrostBlue, 2.6f);
}

void ALGEnemy::MardunHookHint(bool bFire)
{
	const ALGCharacter* A = Arin();
	if (!A || A->IsCinematic() || MardunFinish.Active() || IsDead()) return;
	const double Now = FPlatformTime::Seconds();
	if (!MFt::WantsHookHint(MardunProbe.FightS, MardunProbe.BladeHits, Hooks, GMardunHints, static_cast<float>(Now - GMardunHintAt), bFire)) return;
	++GMardunHints;
	GMardunHintAt = Now;
	if (MardunProbe.HintS < 0.f) MardunProbe.HintS = MardunProbe.FightS;
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(UTF8_TO_TCHAR(bFire ? MFt::SteamHint : MardunProbe.BladeHits > 0 ? MFt::HookHint : MFt::HookHintPlain), ULGProgressSubsystem::Amber, 4.5f);
	UE_LOG(LogLastGod, Log, TEXT("MardunFight: hook hint %d at %.1f s (%s, %d blows before a hook)"), GMardunHints, MardunProbe.FightS, bFire ? TEXT("fire") : TEXT("blades"), MardunProbe.BladeHits);
}

void ALGEnemy::MardunLightHook(bool bOn)
{
	if (bOn == bMardunHookLit) return;
	bMardunHookLit = bOn;
	if (!bOn) ++GMardunHookPrompts;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr) { T->SetHighlight(bOn ? FName(TEXT("IA_Pull")) : NAME_None); T->SetPullWord(bOn ? TEXT("HOOK") : TEXT("")); }
	if (bOn) UE_LOG(LogLastGod, Log, TEXT("MardunFight: PULL reads HOOK (%d of %d) at %.1f s"), GMardunHookPrompts + 1, MFt::HookPromptTimes, MardunProbe.FightS);
}

bool ALGEnemy::TickMardunPursuit(float Dt, float DistM, const FVector& ToArin)
{
	const ALGCharacter* A = Arin();
	if (!A || A->IsCinematic() || IsDead() || IsHidden() || MardunFinish.Active() || MardunDive.Active() || FrozenLeft > 0.f) return false;
	if (GetHealthFraction() <= MFt::FinishAt + 0.001f) return false;
	const MFt::EReach R = MardunPursuit.Tick(Dt, GetWorld()->GetTimeSeconds(), DistM, MFt::PhaseFor(GetHealthFraction()));
	if (R == MFt::EReach::Leap)
	{
		// kept away: he leaps at Arin, a red ring where he will land (LGBossMovesRuntime.cpp plays the leap)
		++MardunProbe.Leaps;
		++BossMovesState.C.Leaps;
		StartBossMove(LGCore::BossMoves::EMove::LeapSmash, ToArin);
		MardunCue(16, TEXT("He leaps at you from afar: get out of the red ring"));
		return true;
	}
	if (R == MFt::EReach::Wave)
	{
		MardunForce = TEXT("wave");
		const bool bBegins = StartKindAttack(DistM);
		UE_LOG(LogLastGod, Log, TEXT("MardunFight: calls for the wave with Arin %.1f m off: %s"), DistM, bBegins ? TEXT("it begins") : TEXT("it does not begin"));
		if (bBegins) { ++MardunProbe.Waves; return true; }
		MardunForce = NAME_None;
	}
	// (phone 168: further than LeapToM a Mardun still in Idle never started the chase: he stood 27 s doing nothing)
	if (R == MFt::EReach::Charge && State == ELGFoeState::Idle) SetState(ELGFoeState::Chase, 0.f);
	return false;
}

void ALGEnemy::MardunRage()
{
	// at half his health he rages: a roar where he stands, quicker from now (MardunFight::TimeDilation), the wave and his
	// strings; two heartwood orbs out of him for Arin (LGCore/LGMardunFight.h)
	bMardunRaged = true;
	ALGCharacter* A = Arin();
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	SetState(ELGFoeState::Recover, 1.2f);
	if (!ShowPose(LGCore::FoePose::EMoment::Roar, Timer / MindClock())) LGAnim::Play(this, TEXT("Foe_Heavy"), 1.2f); // (he roars, LGFoeBody.cpp)
	else PoiseTimer = FMath::Max(PoiseTimer, Timer + 0.1f); // (and no blow cuts it, as with the other bosses: RoarNow)
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) { FX->Spawn(TEXT("shockwave"), Feet, FRotator::ZeroRotator, 1.f, 1.6f); FX->Spawn(TEXT("mardunMist"), Feet, FRotator::ZeroRotator, 1.f, 1.f); }
	LGAudio::Event(this, TEXT("drowned_rise"), GetActorLocation(), 1.f, TEXT("Mardun rages"));
	if (A) if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.5f);
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		if (A) P->SpawnOrbs(A->GetActorLocation() + (GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * 150.f, MFt::HeartwoodOnRage, 1, 0);
		P->Toast(TEXT("The Drowned King rages: quicker now"), ULGProgressSubsystem::FrostBlue, 2.6f);
	}
	UE_LOG(LogLastGod, Log, TEXT("MardunFight: rages at %.1f s (health %.0f%%)"), MardunProbe.FightS, 100.f * GetHealthFraction());
	// (C2-17): and what he says then, and Arin's answer
	if (const ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>())
		if (ALGChapterDirector* D = M->GetDirector()) D->RunScene(TEXT("mardun_rage"));
}

void ALGEnemy::TickMardunR2(float Dt, float DistM)
{
	ALGCharacter* A = Arin();
	const FString Map = GetWorld()->GetMapName();
	// the resume: a fall (this session, this map, the last 15 minutes) brings Arin back to him a little over where she left
	// him (MardunFight::ResumeHealth), raged already if that is under half
	if (!bMardunResumeChecked)
	{
		bMardunResumeChecked = true;
		// each fall is counted with the seconds fought, and from the second fall of a player who fought him a minute
		// and took a tenth off him he rises for his last stand, 15% at most, his blows on Arin at 0.6
		// (MardunFight::LastStand). A Drowned King nobody remembers (another map, 15 minutes on) starts the count again
		bool bLastStand = false;
#if !UE_BUILD_SHIPPING
		// (QA, -devMardunHealth=0.45: he starts at this share of his health, so a short run sees his second half: the wave)
		if (float Q = 0.f; GMardunMem.Lowest >= 1.f && FParse::Value(LGLaunch::Line(), TEXT("devMardunHealth="), Q) && Q > 0.f && Q < 1.f && Health && !IsDead()) { Health->StandBackUp(Q); bMardunRaged = Q <= MFt::Phase2At; }
#endif
		const float At = GMardunMem.Rises(GMardunMap == Map && FPlatformTime::Seconds() - GMardunSeen < 900.0, bLastStand);
		MardunProbe.EarlierS = GMardunMem.FoughtS; // (the summary's verdict takes its time over all the attempts)
		if (CVarMardunResume.GetValueOnGameThread() && At < 1.f && Health && !IsDead())
		{
			Health->StandBackUp(At);
			bMardunRaged = At <= MFt::Phase2At; // (back in his first half he rages at half as the first time)
			MardunBlowScale = bLastStand ? MFt::LastStandBlows : 1.f;
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(bLastStand ? TEXT("The Drowned King can barely stand: finish him") : TEXT("The Drowned King is still wounded"), ULGProgressSubsystem::FrostBlue, 2.6f);
			UE_LOG(LogLastGod, Log, TEXT("MardunFight: resumes at %.0f%% (brought to %.0f%% before), fall %d, %.1f s fought%s"), 100.f * At, 100.f * GMardunMem.Lowest, GMardunMem.Falls, GMardunMem.FoughtS,
				bLastStand ? *FString::Printf(TEXT(": his last stand, his blows at %.2f"), MFt::LastStandBlows) : TEXT(""));
		}
	}
	if (IsDead()) { GMardunMem.Forget(); bMardunRollThrough = false; MardunOpenLeft = 0.f; MardunLightHook(false); return; }
	// the hook taught: in time, a plain line; while the link glows in reach, PULL pulses and reads HOOK (the first few times)
	MardunHookHint(false);
	MardunLightHook(ExposedLeft > 0.f && A && DistM <= MFt::HookReachM && !A->IsCinematic() && (bMardunHookLit || GMardunHookPrompts < MFt::HookPromptTimes));
	GMardunMem.Fought(Dt, GetHealthFraction());
	GMardunSeen = FPlatformTime::Seconds();
	GMardunMap = Map;
	// the opening: the anchor stuck, a parry's reel; it ends with the stagger
	if (MardunOpenLeft > 0.f)
	{
		MardunOpenLeft = State == ELGFoeState::Stagger ? MardunOpenLeft - Dt : 0.f;
		SetTell(10.f + 6.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 12.f), FLinearColor(1.f, 0.62f, 0.08f));
		if (MardunOpenLeft <= 0.f) SetTell(0.f, TellColor);
	}
	// a ring nothing shows any more (a wind-up cut short by the hook, a parry, a stagger)
	if (State != ELGFoeState::Windup && !InBossMove() && !MardunDive.Active()) ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
	// his rage at half health, once he is free to roar
	if (!bMardunRaged && GetHealthFraction() <= MFt::Phase2At && !MardunFinish.Active() && !MardunDive.Active() && FrozenLeft <= 0.f && !InBossMove()
		&& (State == ELGFoeState::Chase || State == ELGFoeState::Idle || State == ELGFoeState::Recover))
		MardunRage();
	// QA: with Arin KiteM+ away, the seconds he stood (chasing or standing, not moving, no move of his own), once Arin has
	// come near him in this attempt (Probe::Seen)
	if (A) MardunProbe.Seen(DistM);
	if (A && !MardunFinish.Active() && !MardunDive.Active() && DistM >= MFt::KiteM)
	{
		MardunProbe.Far(Dt, (State == ELGFoeState::Chase || State == ELGFoeState::Idle) && !InBossMove() && FrozenLeft <= 0.f && GetVelocity().Size2D() < 80.f);
	}
	// Arin rolls through his legs: his capsule lets him by while the roll lasts (behind him a blow takes TakesBehind)
	if (!IsHidden())
	{
		// (the block comes back only once the two bodies are apart: lifted with Arin still inside his capsule, the push-out
		// stood him on hers, 59 cm up for a frame, avg-after-6 at 12.7 s)
		const float Apart = A ? (GetCapsuleComponent()->GetScaledCapsuleRadius() + A->GetCapsuleComponent()->GetScaledCapsuleRadius()) / 100.f + 0.3f : 0.f;
		const bool bThrough = A && ((A->IsDodging() && DistM < 5.f) || (bMardunRollThrough && DistM < Apart));
		if (bThrough != bMardunRollThrough)
		{
			bMardunRollThrough = bThrough;
			GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, bThrough ? ECR_Ignore : ECR_Block);
		}
	}
}

// ---------------- the dive ----------------
void ALGEnemy::StartMardunDive()
{
	MardunDiveFrom = GetActorLocation();
	if (!bMardunMeshBase) { MardunMeshBase = GetMesh()->GetRelativeLocation(); bMardunMeshBase = true; }
	MardunDive.Start();
	++MardunProbe.Dives;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_None); // (on the ice where he stands: nothing pulls the capsule down)
	KindAttack = NAME_None;
	SetState(ELGFoeState::Recover, MardunDive.Total() + 0.5f);
	if (InBossMove()) EndBossMove();
	// he drives the anchor down into the ice and goes through it, upright: the sink has its own clip (it inherited the
	// shackle struggle's, a fall flat that stood back up halfway down in cap-mardun-3)
	Lie = 0.f;
	LGAnim::Play(this, TEXT("Foe_Heavy"), MFt::DiveSink + 0.2f);
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
	{
		FX->Spawn(TEXT("crack"), Feet, FRotator::ZeroRotator, 1.f, 1.6f);
		FX->Spawn(TEXT("mardunMist"), Feet, FRotator::ZeroRotator, 1.f, 1.f);
	}
	LGAudio::Event(this, TEXT("drowned_rise"), GetActorLocation(), 1.f, TEXT("Mardun dives"));
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); P && MardunProbe.Dives <= 2) P->Toast(TEXT("He sinks under the ice: watch where it cracks"), ULGProgressSubsystem::FrostBlue, 2.f);
	UE_LOG(LogLastGod, Log, TEXT("MardunFight: dive at %.1f s (health %.0f%%)"), MardunProbe.FightS, 100.f * GetHealthFraction());
}

bool ALGEnemy::TickMardunDive(float Dt)
{
	if (!MardunDive.Active()) return false;
	ALGCharacter* A = Arin();
	const MFt::EDive Entered = MardunDive.Tick(Dt);
	GetMesh()->SetRelativeLocation(MardunMeshBase - FVector(0, 0, MardunDive.SinkCm()));
	SetTell(MardunDive.Step == MFt::EDive::Sink ? 10.f : MardunDive.Step == MFt::EDive::Rise ? 14.f : 0.f, MardunBlue);
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (Entered == MFt::EDive::Under) SetGone(true);
	if (Entered == MFt::EDive::Under) GetCharacterMovement()->SetMovementMode(MOVE_None);
	if (Entered == MFt::EDive::Mark && A)
	{
		// where he comes up: in front of Arin, on the ice, facing him (out of a wall or off the ice: beside him)
		const FVector Fwd = A->GetActorForwardVector().GetSafeNormal2D();
		const float Ahead = MFt::DiveAheadM * 100.f + GetCapsuleComponent()->GetScaledCapsuleRadius();
		FVector To = A->GetActorLocation() + Fwd * Ahead;
		bool bFound = false;
		for (const float Turn : { 0.f, 45.f, -45.f, 90.f, -90.f, 180.f })
		{
			const FVector Try = A->GetActorLocation() + Fwd.RotateAngleAxis(Turn, FVector::UpVector) * Ahead;
			FHitResult Wall;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGMardunRise), false, this);
			Q.AddIgnoredActor(A);
			if (GetWorld()->LineTraceSingleByObjectType(Wall, A->GetActorLocation(), Try, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
			const FVector G = GroundedAt(Try, &bFound);
			// (flat ice only: a bank or a lip under his footprint stood his 2.2 m capsule on its rim, his feet 18 cm over
			// the floor: after-expert-1)
			if (bFound && FMath::Abs(G.Z - Half - (A->GetActorLocation().Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())) < 120.f && FloorSpreadCm(G) <= MFt::RiseFlatCm) { To = G; break; }
			bFound = false;
		}
		if (!bFound) To = GroundedAt(MardunDiveFrom);
		MardunDiveTo = To;
		SetActorLocationAndRotation(To, FRotator(0.f, (A->GetActorLocation() - To).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (FX) FX->Spawn(TEXT("crack"), To - FVector(0, 0, Half), FRotator::ZeroRotator, 1.f, 1.8f);
		LGAudio::Event(this, TEXT("foe.tell_heavy"), To, 1.f, TEXT("Mardun rise cue"));
	}
	if (MardunDive.MarkUp() && MardunDive.Step != MFt::EDive::Done)
		ShowBossRing(MardunDiveTo - FVector(0, 0, Half), 2.4f, 0.5f + 0.5f * FMath::Sin(MardunDive.T * 16.f));
	if (Entered == MFt::EDive::Rise)
	{
		SetActorHiddenInGame(false);
		if (FX) { FX->Spawn(TEXT("shockwave"), MardunDiveTo - FVector(0, 0, Half), FRotator::ZeroRotator, 1.f, 1.4f); FX->Spawn(TEXT("mardunMist"), MardunDiveTo - FVector(0, 0, Half), FRotator::ZeroRotator, 1.f, 1.f); }
		LGAudio::Event(this, TEXT("drowned_rise"), MardunDiveTo, 1.f, TEXT("Mardun rises"));
		// (the slam he rises into: its stroke comes with the blow, a second and a half from now. It was over in a third
		// of a second, before he was out of the ice)
		LastBlow = LGCore::FoeBrain::EBlow::Slam;
		PlaySwing(TEXT("Foe_Heavy"), MFt::DiveRise + 0.7f + 0.6f, (MFt::DiveRise + RedTellS(0.7f) + 0.08f) / MindClock());
	}
	if (Entered == MFt::EDive::Done)
	{
		GetMesh()->SetRelativeLocation(MardunMeshBase);
		ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
		SetGone(false);
		// rises straight into a slam (its tell is the rise itself, so a short one)
		KindAttack = TEXT("slam");
		WindupDuration = 0.7f;
		SetState(ELGFoeState::Windup, 0.7f);
		SwingLead = -1.f; // (from here on the wind-up says when it lands)
		AttackTime = 0.f;
		bHit = false;
		KindStringLeft = 0;
		BossMovesState.InRow = 0; // (the blows on him as he sank are not a beating to escape from when he is up)
		UE_LOG(LogLastGod, Log, TEXT("MardunFight: rose %.1f m from Arin at %.1f s"), A ? FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) / 100.f : -1.f, MardunProbe.FightS);
	}
	return true;
}

// ---------------- the finisher ----------------
void ALGEnemy::StartMardunFinish()
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	const bool bAuto = Mode && Mode->IsAutomated();
	MardunFinish.AutoMiss = bAuto ? CVarQAMardunMiss.GetValueOnGameThread() : -1;
	OnMardunFinish(MardunFinish.Start(bAuto));
	if (InBossMove()) EndBossMove();
	if (MardunDive.Active()) { MardunDive.Step = MFt::EDive::Done; GetMesh()->SetRelativeLocation(MardunMeshBase); SetGone(false); ShowBossRing(FVector::ZeroVector, 0.f, 0.f); }
	if (FrozenLeft > 0.f) { GetMesh()->SetRelativeLocation(FreezeMeshBase); if (Look) Look->SetLightBoost(0.f); }
	FrozenLeft = 0.f;
	ExposedLeft = 0.f;
	KindAttack = NAME_None;
	ShowBossRing(FVector::ZeroVector, 0.f, 0.f);
	SetState(ELGFoeState::Stagger, 30.f);
	MardunHpPerBlow = Health->GetHealth() / (MFt::Beats() + 1);
	MardunStandFrom = A->GetActorLocation();
	// (the lens goes to Arin's left, his free side: the hammer is in his right hand and swings across in front of him;
	// the scene opens on a cut, so the play camera's side does not bind it)
	MardunCamSide = -1.f;
	A->SetFinisherFoe(this);
	if (A->HasHammer()) A->bHammerScene = true; // (his own hammer in his hands for the beatdown)
	LGAnim::Play(this, TEXT("Foe_Hit"), 1.2f);
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("mardunHit"), Look ? Look->WeakPoint() : GetActorLocation(), GetActorRotation(), 1.f, 1.8f);
	LGAudio::Event(this, TEXT("hook_bite"), GetActorLocation(), 1.f, TEXT("Mardun breaks"));
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The Drowned King breaks: finish him"), ULGProgressSubsystem::FrostBlue, 2.f);
	UE_LOG(LogLastGod, Log, TEXT("MardunFight: finisher starts at %.1f s (health %.0f, auto %d, miss %d)"), MardunProbe.FightS, Health->GetHealth(), bAuto ? 1 : 0, MardunFinish.AutoMiss);
}

void ALGEnemy::OnMardunFinish(MFt::EEvent E)
{
	if (E == MFt::EEvent::None) return;
	ALGCharacter* A = Arin();
	const MFt::Beat& B = MardunFinish.Current();
	switch (E)
	{
	case MFt::EEvent::PromptShown:
		LGAudio::Event(this, TEXT("foe.tell_heavy"), GetActorLocation(), 0.6f, TEXT("finisher prompt"));
		UE_LOG(LogLastGod, Log, TEXT("MardunFight: prompt %d %s (%s) shown"), MardunFinish.Ix + 1, UTF8_TO_TCHAR(B.Word), B.Prompt == MFt::EPrompt::Tap ? TEXT("TAP") : B.Prompt == MFt::EPrompt::Hold ? TEXT("HOLD") : TEXT("SWIPE"));
		break;
	case MFt::EEvent::Swing:
		if (A) A->FinisherBlow(UTF8_TO_TCHAR(B.Clip), B.Len);
		UE_LOG(LogLastGod, Log, TEXT("MardunFight: blow %d %s %s"), MardunFinish.Ix + 1, UTF8_TO_TCHAR(B.Clip), MardunFinish.bWeak ? TEXT("weak (the prompt ran out)") : TEXT("full"));
		break;
	case MFt::EEvent::Hit:
	case MFt::EEvent::Killed:
	{
		const float K = MardunFinish.bWeak ? MFt::WeakShare : 1.f;
		const FVector At = Look ? Look->WeakPoint() : GetActorLocation() + FVector(0, 0, 150.f * GetActorScale3D().Z);
		const FVector Dir = A ? GetActorLocation() - A->GetActorLocation() : GetActorForwardVector();
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("mardunHit"), At, Dir.Rotation(), K, 1.2f + 0.8f * K);
			FX->SpawnHit(TEXT("Mardun"), this, At, Dir, 0.5f * K, GetActorScale3D().Z);
			if (E == MFt::EEvent::Killed && A)
			{
				const FVector Feet = A->GetActorLocation() + A->GetActorForwardVector() * 120.f - FVector(0, 0, A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				FX->Spawn(TEXT("shockwave"), Feet, A->GetActorRotation(), 1.f, 1.8f);
				FX->Spawn(TEXT("crack"), Feet, A->GetActorRotation(), 1.f, 1.6f);
			}
		}
		LGAudio::Event(this, E == MFt::EEvent::Killed ? TEXT("hammer.slam") : TEXT("hammer.impact"), At, 0.6f + 0.4f * K, UTF8_TO_TCHAR(B.Clip));
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>(); Stop && A) Stop->Freeze(A, this, E == MFt::EEvent::Killed ? 0.2f : 0.06f + 0.08f * K);
		MardunCamKick = B.Shake * K * 14.f;
		MardunCamKickT = 0.f;
		if (A && A->GetCameraRig()) A->GetCameraRig()->AddTrauma(0.3f * K + (E == MFt::EEvent::Killed ? 0.3f : 0.f));
		if (E == MFt::EEvent::Hit)
		{
			static const TCHAR* Reel[3] = { TEXT("Foe_Hit_Left"), TEXT("Foe_Hit_Right"), TEXT("Foe_Hit") };
			LGAnim::Play(this, Reel[FMath::Clamp(MardunFinish.Ix, 0, 2)], 0.9f);
			Health->ApplyDamage(FMath::Min(Health->GetHealth() - 1.f, MardunHpPerBlow * (MardunFinish.bWeak ? 0.6f : 1.f)));
			UE_LOG(LogLastGod, Log, TEXT("MardunFight: blow %d lands %s (health %.0f)"), MardunFinish.Ix + 1, MardunFinish.bWeak ? TEXT("weak") : TEXT("full"), Health->GetHealth());
		}
		else
		{
			// the last blow: the shackle-link shatters and the Drowned King goes down
			FLGHit Kill;
			Kill.Damage = 1e5f;
			Kill.Stagger = ELGStagger::Knockdown;
			Kill.Source = ELGSource::Heavy;
			Kill.HitStop = 0.f;
			Kill.bBreakPoise = true;
			Kill.MoveId = TEXT("MardunFinish");
			Kill.From = A ? A->GetActorLocation() : GetActorLocation() - GetActorForwardVector() * 300.f;
			Kill.Contact = At;
			BossMovesState.InRow = 0;
			EvadeLeft = 0.f;
			// (set first: his death logs the summary from inside ReceiveHit)
			MardunProbe.bFinished = true;
			ReceiveHit(Kill);
			UE_LOG(LogLastGod, Log, TEXT("MardunFight: the finishing blow (%s); dead %d"), MardunFinish.bWeak ? TEXT("weak") : TEXT("full"), IsDead() ? 1 : 0);
			MardunProbe.bFinished = IsDead();
			LogMardunSummary(TEXT("finisher"));
		}
		break;
	}
	case MFt::EEvent::Ended:
		EndMardunFinish(A);
		break;
	default:
		break;
	}
}

bool ALGEnemy::TickMardunFinish()
{
	if (Kind != ELGFoeKind::Mardun || !MardunFinish.Active()) return false;
	ALGCharacter* A = Arin();
	if (!A || A->GetHealth()->IsDead())
	{
		MardunFinish.Abort();
		EndMardunFinish(A);
		return false;
	}
	const float Real = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.05f);
	// (the window and the blows on real time; the prompt slows the world so it reads)
	const float Scale = MardunFinish.TimeScale();
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(this), Scale, 0.01f)) UGameplayStatics::SetGlobalTimeDilation(this, Scale);
	bMardunSlowed = Scale < 1.f;
	OnMardunFinish(MardunFinish.Tick(Real));
	if (!MardunFinish.Active()) return !IsDead();
	// Arin steps in to stand before him, facing him (eased over the intro; then held there)
	if (!IsDead())
	{
		const FVector Me = GetActorLocation();
		const FVector Away = (MardunStandFrom - Me).GetSafeNormal2D();
		const FVector Stand = Me + Away * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 150.f);
		const bool bStandIntro = MardunFinish.Step == MFt::EStep::Intro;
		const float U = bStandIntro ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(MardunFinish.T / MFt::IntroSeconds, 0.f, 1.f)) : 1.f;
		FVector P = FMath::Lerp(MardunStandFrom, Stand, U);
		// (level, as the hammer finisher's pair mark: aimed at the floor's height under the mark, the full capsule's sweep met
		// the glasswater's heaved ice or a slab and stopped short, and from there every frame of the beatdown, metres from him)
		P.Z = A->GetActorLocation().Z;
		const FRotator Face(0.f, (Me - P).Rotation().Yaw, 0.f);
		const float StandSwept = LGSolid::SweepTo(A, P, &Face, this);
		// the intro done and the way still blocked (a rise in the ice, a slab between): set down on the mark's own floor, or
		// the nearest clear place round it, never left short of him for the four blows
		if (!bStandIntro && StandSwept < 1.f)
		{
			bool bStandFloor = false;
			const FVector StandFloor = GroundFor(GetWorld(), A, Stand, &bStandFloor);
			LGSolid::Place(A, bStandFloor ? StandFloor : FVector(Stand.X, Stand.Y, P.Z), &Face, 150.f);
		}
		// (QA: how far off the mark Arin stands as the first prompt shows: the summary's stand_gap_cm, Tools/mardun_gate.py)
		if (MardunFinish.PromptUp() && MardunFinish.Ix == 0 && MardunProbe.StandGapCm < 0.f) MardunProbe.StandGapCm = static_cast<float>(FVector::Dist2D(A->GetActorLocation(), Stand));
		SetActorRotation(FRotator(0.f, (P - Me).Rotation().Yaw, 0.f));
	}
	MardunFinishCamera(A, Real);
	TickMardunProbe(Real * MardunFinish.TimeScale(), FVector::Dist2D(GetActorLocation(), A->GetActorLocation()) / 100.f);
	// (dead under the last blow: the corpse's own tick runs on, the lens holds the fall until the scene ends)
	return !IsDead();
}

void ALGEnemy::MardunFinishCamera(ALGCharacter* A, float Real)
{
	APlayerController* PC = A ? Cast<APlayerController>(A->GetController()) : nullptr;
	if (!PC) return;
	if (!V3Cam)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		V3Cam = GetWorld()->SpawnActor<ACameraActor>(SP);
		if (!V3Cam) return;
		V3Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	// the pair's frame: X from Arin to him, Y to the lens's side; H his height
	const FVector Me = GetActorLocation(), Ar = A->GetActorLocation();
	const FVector X = (Me - Ar).GetSafeNormal2D();
	const FVector Y = FVector::CrossProduct(FVector::UpVector, X) * MardunCamSide;
	const float Ground = Ar.Z - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float H = BodyHeight();
	const bool bWide = MardunFinish.Step == MFt::EStep::Kill || MardunFinish.Ix + 1 >= MFt::Beats();
	FVector Pos, Aim;
	float Fov;
	if (!bWide)
	{
		// close: off Arin's free shoulder, a little behind him, low: Arin from the knees up and the giant's chest and link,
		// the hammer swinging across between them (cap-mardun-2: from behind his hammer shoulder the head filled the lens)
		Pos = FVector(Ar.X, Ar.Y, Ground) - X * 200.f + Y * 520.f + FVector(0, 0, 150.f);
		Aim = (Look ? Look->WeakPoint() : Me + FVector(0, 0, H * 0.55f)) * 0.45f + FVector(Ar.X, Ar.Y, Ground + 130.f) * 0.55f + X * 60.f;
		Fov = 40.f; // vertical (66 across on 16:9; 66 across on a 20:9 phone was only 33.5 tall)
	}
	else
	{
		// the last blow: out to the side and back toward Arin, the two of them whole and the ice under them (straight from
		// the side his anchor, held across his body, hid Arin in cap-mardun-2; three-quarters from behind Arin parts them)
		const FVector O(0.5f * (Me.X + Ar.X), 0.5f * (Me.Y + Ar.Y), Ground);
		Pos = O + Y * (H * 0.8f + 420.f) - X * (H * 0.35f + 200.f) + FVector(0, 0, 220.f);
		Aim = O + FVector(0, 0, H * 0.38f);
		Fov = 35.f; // vertical (58 across on 16:9)
	}
	// the lens stays out of rock and ice: pulled in toward the pair when something stands between
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGMardunLens), false, this);
		Q.AddIgnoredActor(A);
		FHitResult Hit;
		const float Full = static_cast<float>(FVector::Dist(Aim, Pos));
		if (Full > 150.f && GetWorld()->SweepSingleByObjectType(Hit, Aim, Pos, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(22.f), Q) && !Hit.bStartPenetrating)
			Pos = Aim + (Pos - Aim) * (FMath::Clamp(Hit.Distance - 8.f, 150.f, Full) / Full);
	}
	// each blow's kick, along the blow
	MardunCamKickT += Real;
	Pos += (X * 0.6f + FVector(0, 0, -0.8f)) * MardunCamKick * FMath::Exp(-MardunCamKickT / 0.12f) * FMath::Cos(MardunCamKickT * 2.f * PI * 13.f);
	const bool bCut = !bMardunCamOn || (bWide && FVector::Dist(MardunCamPos, Pos) > 400.f);
	if (bCut) { MardunCamPos = Pos; MardunCamLook = Aim; }
	else
	{
		const float Ease = 1.f - FMath::Exp(-Real * 6.f);
		MardunCamPos = FMath::Lerp(MardunCamPos, Pos, Ease);
		MardunCamLook = FMath::Lerp(MardunCamLook, Aim, Ease);
	}
	// (phone 168: in the beatdown his head was above the frame): Fov is the vertical view, turned into the
	// viewport's horizontal one as ULGCameraRig does, and the view tilts so his whole body, crest to knees, is inside
	float Aspect = 16.f / 9.f;
	if (GEngine && GEngine->GameViewport) { FVector2D Sz; GEngine->GameViewport->GetViewportSize(Sz); if (Sz.X > 1.f && Sz.Y > 1.f) Aspect = Sz.X / Sz.Y; }
	const float HFov = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov) * 0.5f) * Aspect));
	FRotator CamRot = (MardunCamLook - MardunCamPos).Rotation();
	{
		// (his crest from the same body box the guard's giant framing reads, LGUE3::BodyBox, and the fitted
		// pitch eased like the lens, so a raised hammer's grown bounds do not bob the view up with each swing)
		const FBox GB = LGUE3::BodyBox(this);
		const float Top = GB.IsValid ? static_cast<float>(GB.Max.Z) : static_cast<float>(GetMesh()->Bounds.Origin.Z + GetMesh()->Bounds.BoxExtent.Z), FeetZ = GetFeetZ();
		const float HeadDeg = static_cast<float>((FVector(Me.X, Me.Y, Top) - MardunCamPos).Rotation().Pitch);
		const float KneeDeg = static_cast<float>((FVector(Me.X, Me.Y, FeetZ + LGCore::CamSteady::GiantKneeShare * (Top - FeetZ)) - MardunCamPos).Rotation().Pitch);
		const float FitPitch = LGCore::CamSteady::GiantFitPitch(static_cast<float>(FRotator::NormalizeAxis(CamRot.Pitch)), HeadDeg, KneeDeg, Fov * 0.5f, LGCore::CamSteady::GiantEdgeDeg);
		if (bCut) MardunCamPitch = FitPitch;
		else MardunCamPitch = FMath::FInterpTo(MardunCamPitch, FitPitch, Real, 5.f);
		CamRot.Pitch = MardunCamPitch;
	}
	V3Cam->SetActorLocationAndRotation(MardunCamPos, CamRot);
	V3Cam->GetCameraComponent()->SetFieldOfView(HFov);
	if (!bMardunCamOn) { PC->SetViewTargetWithBlend(V3Cam.Get(), 0.25f); bMardunCamOn = true; }
}

void ALGEnemy::EndMardunFinish(ALGCharacter* A)
{
	if (bMardunSlowed || !FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(this), 1.f)) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	bMardunSlowed = false;
	if (A)
	{
		if (A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		A->bHammerScene = false;
		if (APlayerController* PC = Cast<APlayerController>(A->GetController()); PC && bMardunCamOn) PC->SetViewTargetWithBlend(A, 0.4f);
	}
	bMardunCamOn = false;
	UE_LOG(LogLastGod, Log, TEXT("MardunFight: finisher ends (prompts %d shown, %d landed, %d weak)"), MardunFinish.Shown, MardunFinish.Landed, MardunFinish.Weak);
}
