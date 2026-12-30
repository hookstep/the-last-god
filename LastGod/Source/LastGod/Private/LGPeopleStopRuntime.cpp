// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPeopleStopRuntime.h"

#include "LGCharacter.h"
#include "LGHealthComponent.h"
#include "LGLaterOpen.h"
#include "LGSolid.h"
#include "LastGod.h"

#include "Animation/SkeletalMeshActor.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace PS = LGCore::PeopleStop;

static TAutoConsoleVariable<int32> CVarPeopleStop(TEXT("lg.PeopleStop"), 1, TEXT("Arin stops at the people of the story and slides past them; 0: he walks through them, as before"));

namespace
{
	constexpr float PeopleNearCm = 260.f;     // whoever is further off is not looked at
	constexpr float PeopleStepCm = static_cast<float>(PS::StepCm);
	const TCHAR* PeopleTag = TEXT("LGWho:");
	TWeakObjectPtr<ULGPeopleStop> PeopleRule;

	FCollisionResponseParams PeopleGround(const UCapsuleComponent* Cap)
	{
		FCollisionResponseParams RP;
		RP.CollisionResponse = Cap->GetCollisionResponseToChannels();
		RP.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		RP.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		return RP;
	}
	bool PeopleNamed(const AActor* A)
	{
		for (const FName& T : A->Tags) if (T.ToString().StartsWith(PeopleTag)) return true;
		return false;
	}
	// ground he can stand on under At, no more than a step up or down from his feet; OutZ: his middle there. Never the black water, which
	// lies over ground of its own (LGIceRuntime.h): nobody is led or eased into it
	bool PeopleFloor(const ALGCharacter* A, const FVector& At, float FeetZ, float& OutZ)
	{
		const UCapsuleComponent* Cap = A->GetCapsuleComponent();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPeopleFloor), false, A);
		FHitResult Hit;
		if (!A->GetWorld()->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, FeetZ + PeopleStepCm), FVector(At.X, At.Y, FeetZ - PeopleStepCm - 5.f), Cap->GetCollisionObjectType(), Q, PeopleGround(Cap))) return false;
		if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.7f) return false;
		if (ALGBlackWater::Wets(A->GetWorld(), Hit.ImpactPoint)) return false;
		OutZ = static_cast<float>(Hit.ImpactPoint.Z) + Cap->GetScaledCapsuleHalfHeight() + 2.2f + Cap->GetScaledCapsuleRadius() * (1.f / static_cast<float>(Hit.ImpactNormal.Z) - 1.f);   // (on a slope a round sole stands higher)
		return true;
	}

	struct FPeopleWorld : PS::FWorld
	{
		const ALGCharacter* A = nullptr;
		virtual bool Open(PS::FPt From, PS::FPt To) const override
		{
			const float Feet = static_cast<float>(A->GetActorLocation().Z) - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			float Z = 0.f;
			return PeopleFloor(A, FVector(To.X, To.Y, 0.0), Feet, Z) && LGSolid::PathClear(A, FVector(From.X, From.Y, A->GetActorLocation().Z + 8.0), FVector(To.X, To.Y, Z + 8.0));
		}
	};
}

ULGPeopleStop::ULGPeopleStop()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void ULGPeopleStop::Install(ALGCharacter* InArin)
{
	if (!InArin || InArin->FindComponentByClass<ULGPeopleStop>()) return;
	ULGPeopleStop* C = NewObject<ULGPeopleStop>(InArin, TEXT("PeopleStop"));
	C->RegisterComponent();
	// (after his movement; his body is posed after it, from the speed it left him, and his own tick comes after it too)
	C->AddTickPrerequisiteComponent(InArin->GetCharacterMovement());
	// (and the hidden body his steps come from, LGMotion::SetupDriver: he would tread on the spot against a person at the speed he no longer has)
	if (USkeletalMeshComponent* Body = InArin->GetMesh())
	{
		Body->AddTickPrerequisiteComponent(C);
		if (USkeletalMeshComponent* Driver = Cast<USkeletalMeshComponent>(Body->GetAttachParent())) Driver->AddTickPrerequisiteComponent(C);
	}
	InArin->AddTickPrerequisiteComponent(C);
	PeopleRule = C;
}

void ULGPeopleStop::Name(AActor* Body, const FString& Who)
{
	if (!Body) return;
	Body->Tags.AddUnique(FName(*(FString(PeopleTag) + Who)));
	// (a carved one is a person only by this name: he was not taken as he was spawned)
	if (ULGPeopleStop* C = PeopleRule.Get(); C && Body->IsA<AStaticMeshActor>() && C->GetWorld() == Body->GetWorld()) C->Take(Body);
}

ALGCharacter* ULGPeopleStop::Arin() const { return Cast<ALGCharacter>(GetOwner()); }

// ---------------------------------------------------------------- who there is
void ULGPeopleStop::OnRegister()
{
	Super::OnRegister();
	UWorld* W = GetWorld();
	if (!W || !W->IsGameWorld()) return;
	TakeAll();
	if (!Spawned.IsValid()) Spawned = W->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ULGPeopleStop::Take));
	if (!LevelIn.IsValid()) LevelIn = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ULGPeopleStop::OnLevel);
}

void ULGPeopleStop::OnUnregister()
{
	if (UWorld* W = GetWorld(); W && Spawned.IsValid()) W->RemoveOnActorSpawnedHandler(Spawned);
	if (LevelIn.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(LevelIn);
	Spawned.Reset();
	LevelIn.Reset();
	Super::OnUnregister();
}

void ULGPeopleStop::OnLevel(ULevel*, UWorld* World) { if (World && World == GetWorld()) TakeAll(); }

void ULGPeopleStop::TakeAll()
{
	if (UWorld* W = GetWorld()) for (TActorIterator<AActor> It(W); It; ++It) Take(*It);
}

// (a spawned one has no body yet: what he is, is seen when Arin first comes near him)
void ULGPeopleStop::Take(AActor* A)
{
	if (!A || !(A->IsA<ASkeletalMeshActor>() || A->IsA<ALGSaltSitter>() || A->IsA<ALGQessalWoman>() || (A->IsA<AStaticMeshActor>() && PeopleNamed(A)))) return;
	People.RemoveAllSwap([A](const FPerson& P) { return !P.Who.IsValid() || P.Who.Get() == A; }, EAllowShrinking::No);
	FPerson P;
	P.Who = A;
	P.Id = NextId++;
	People.Add(P);
}

FString ULGPeopleStop::NameOf(const FPerson& P) const
{
	const AActor* A = P.Who.Get();
	if (!A) return TEXT("nobody");
	for (const FName& T : A->Tags)
		if (const FString S = T.ToString(); S.StartsWith(PeopleTag)) return S.Mid(FCString::Strlen(PeopleTag));
	const USkeletalMesh* M = P.Mesh.Get();
	return M ? FString::Printf(TEXT("%s (%s)"), *A->GetName(), *M->GetName()) : A->GetName();
}

// whether P is a person who stands, sits or walks there, seen, at Arin's height; and where
bool ULGPeopleStop::Stands(FPerson& P, float Dt, float FeetZ, float HeadZ, PS::FBody& Out)
{
	AActor* A = P.Who.Get();
	if (!A || A->IsHidden() || A->GetAttachParentActor()) return false;       // (attached: carried, or aboard something that moves)
	UPrimitiveComponent* Body = P.Body.Get();
	if (!Body)
	{
		if (const ASkeletalMeshActor* S = Cast<ASkeletalMeshActor>(A)) Body = S->GetSkeletalMeshComponent();
		else if (A->IsA<ALGSaltSitter>()) Body = Cast<UPrimitiveComponent>(A->GetDefaultSubobjectByName(TEXT("Figure")));
		else if (const AStaticMeshActor* Carved = Cast<AStaticMeshActor>(A)) Body = Carved->GetStaticMeshComponent();
		else Body = A->FindComponentByClass<USkeletalMeshComponent>();
		if (!Body) return false;
		P.Body = Body;
	}
	if (!Body->IsVisible() || !Body->IsRegistered()) return false;

	const FVector At = A->GetActorLocation();
	const float Size = FMath::Clamp(static_cast<float>(FMath::Max(A->GetActorScale3D().X, A->GetActorScale3D().Y)), 0.6f, 2.5f);
	FVector2D Middle;
	float Low, High;
	if (const USkeletalMeshComponent* S = Cast<USkeletalMeshComponent>(Body))
	{
		const USkeletalMesh* M = S->GetSkeletalMeshAsset();
		if (!M) return false;
		if (P.Mesh.Get() != M)
		{
			P.Mesh = M;
			P.Pelvis = S->GetBoneIndex(TEXT("pelvis"));
			P.Head = S->GetBoneIndex(TEXT("head"));
			P.FootL = S->GetBoneIndex(TEXT("foot_l"));
			P.FootR = S->GetBoneIndex(TEXT("foot_r"));
			P.bHuman = P.Pelvis != INDEX_NONE && P.Head != INDEX_NONE && P.FootL != INDEX_NONE && P.FootR != INDEX_NONE && S->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE;
			P.bOff = false;
		}
		if (!P.bHuman) return false;
		const FVector Hip = S->GetBoneTransform(P.Pelvis).GetLocation(), Head = S->GetBoneTransform(P.Head).GetLocation();
		Low = static_cast<float>(FMath::Min(S->GetBoneTransform(P.FootL).GetLocation().Z, S->GetBoneTransform(P.FootR).GetLocation().Z)) - 8.f * Size;
		High = static_cast<float>(Head.Z) + 14.f * Size;
		// (down: beaten, dead, or raised on his hands by the well)
		if (!PS::Upright(Low, High, Head.Z, Hip.Z, Size)) return false;
		Middle = FVector2D(Hip);
	}
	else
	{
		const UStaticMeshComponent* F = Cast<UStaticMeshComponent>(Body);
		if (!F || !F->GetStaticMesh()) return false;
		Middle = FVector2D(F->Bounds.Origin);
		Low = static_cast<float>(F->Bounds.Origin.Z - F->Bounds.BoxExtent.Z);
		High = static_cast<float>(F->Bounds.Origin.Z + F->Bounds.BoxExtent.Z);
	}
	if (!PS::Meets(Low, High, FeetZ, HeadZ)) return false;

	// (his breath and his sway move nobody: his middle is taken anew only when he has shifted)
	const double Now = A->GetWorld()->GetTimeSeconds();
	const FVector2D Off = Middle - FVector2D(At);
	if (!P.bOff || FVector2D::DistSquared(Off, P.Off) > 12.0 * 12.0) { P.Off = Off; P.bOff = true; }
	const FVector2D Here = FVector2D(At) + P.Off;
	if (Dt > 0.f)
	{
		const FVector2D V = P.SeenAt + 1 == GFrameCounter ? (Here - P.Was) / Dt : FVector2D::ZeroVector;
		const double Speed = V.Size();
		if (Speed > 20.0 && Speed < 1500.0) { P.WalksUntil = Now + 0.2; Out.Vel = { V.X, V.Y }; }   // (faster: set down somewhere, not walking)
		P.Was = Here;
		P.SeenAt = GFrameCounter;
	}
	Out.Id = P.Id;
	Out.At = { Here.X, Here.Y };
	Out.bWalks = Now < P.WalksUntil;
	Out.Round = PS::BodyCm * Size + Arin()->GetCapsuleComponent()->GetScaledCapsuleRadius();
	return true;
}

// ---------------------------------------------------------------- Arin
// the player has him: on his feet or in a jump of his own
bool ULGPeopleStop::Active() const
{
	const ALGCharacter* A = Arin();
	if (!A || CVarPeopleStop.GetValueOnGameThread() == 0) return false;
	if (A->IsCinematic() || A->IsSeized() || A->IsHoldingAirPose() || A->IsFinisherScene() || A->GetFinisherFoe() || A->IsFallDying()) return false;
	if (!A->IsPlayerControlled() || A->IsHidden() || A->GetAttachParentActor() || !A->GetHealth() || A->GetHealth()->IsDead()) return false;
	if (A->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return false;
	const EMovementMode M = A->GetCharacterMovement()->MovementMode;
	return M == MOVE_Walking || M == MOVE_NavWalking || M == MOVE_Falling;
}

void ULGPeopleStop::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(Dt, Type, Tick);
	Run(Dt);
}

void ULGPeopleStop::Run(float Dt)
{
	ALGCharacter* A = Arin();
	if (!Active()) { if (bOn) Rule.Forget(); bOn = false; return; }
	const FVector Now = A->GetActorLocation();
	// (set down somewhere else: whoever stands there is an overlap that was there)
	if (!bOn || FVector::DistSquared2D(Now, Last) > FMath::Square(FMath::Max(170.f, 2500.f * Dt))) { Rule.Forget(); Last = Now; bOn = true; }

	const float Half = A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = static_cast<float>(Now.Z) - Half;
	PS::FBody Near[PS::Most];
	double Far2[PS::Most];
	int32 Num = 0;
	for (FPerson& P : People)
	{
		const AActor* W = P.Who.Get();
		if (!W) continue;
		const FVector To = W->GetActorLocation() - Now;
		const double D2 = To.X * To.X + To.Y * To.Y;
		if (D2 > PeopleNearCm * PeopleNearCm || FMath::Abs(To.Z) > 600.0) continue;
		// (more than the rule holds: the nearest)
		int32 At = Num;
		if (Num == PS::Most)
		{
			for (int32 I = 0; I < Num; ++I) if (At == PS::Most ? Far2[I] > D2 : Far2[I] > Far2[At]) At = I;
			if (At == PS::Most) continue;
		}
		PS::FBody B;
		if (!Stands(P, Dt, Feet, Feet + 2.f * Half, B)) continue;
		Near[At] = B;
		Far2[At] = D2;
		if (At == Num) ++Num;
	}
	if (Num == 0) { Rule.Forget(); Last = Now; return; }

	UCharacterMovementComponent* Mv = A->GetCharacterMovement();
	FPeopleWorld World;
	World.A = A;
	PS::FIn In;
	In.Was = { Last.X, Last.Y };
	In.Now = { Now.X, Now.Y };
	In.Vel = { Mv->Velocity.X, Mv->Velocity.Y };
	const FVector Stick = Mv->GetCurrentAcceleration() / FMath::Max(1.f, Mv->GetMaxAcceleration());   // (nothing while a move or a blow has him)
	In.Stick = { Stick.X, Stick.Y };
	In.PaceCmS = Mv->GetMaxSpeed();
	In.Dt = Dt;
	In.Bodies = Near;
	In.Num = Num;
	In.World = &World;
	const PS::FOut Out = Rule.Step(In);
	if (Out.Vel.X != In.Vel.X || Out.Vel.Y != In.Vel.Y) Mv->Velocity = FVector(Out.Vel.X, Out.Vel.Y, Mv->Velocity.Z);
	if (Out.bMoves) Move(Out, Near, Num);
	Last = A->GetActorLocation();
	if (Out.Touched >= 0 || Out.Gave >= 0)
		for (FPerson& P : People)
		{
			if (P.Id == Out.Touched && !P.bTouched)
			{
				P.bTouched = true;
				UE_LOG(LogLastGod, Log, TEXT("PeopleStop: Arin stops at %s, %.0f cm"), *NameOf(P), FVector2D::Distance(FVector2D(Last), P.Was));
			}
			if (P.Id == Out.Gave && !P.bGave)
			{
				P.bGave = true;
				UE_LOG(LogLastGod, Log, TEXT("PeopleStop: %s lets Arin through"), *NameOf(P));
			}
		}
}

// to the place the rule gives, as a body goes: never into a wall, never off an edge
void ULGPeopleStop::Move(const PS::FOut& Out, const PS::FBody* Near, int32 Num)
{
	ALGCharacter* A = Arin();
	const FVector Now = A->GetActorLocation();
	// (on a slope: the height he had on that part of this frame's way)
	const FVector2D Way(Now.X - Last.X, Now.Y - Last.Y);
	const double L2 = Way.SizeSquared();
	const double T = L2 > 0.01 ? FMath::Clamp(((Out.At.X - Last.X) * Way.X + (Out.At.Y - Last.Y) * Way.Y) / L2, 0.0, 1.0) : 1.0;
	FVector To(Out.At.X, Out.At.Y, FMath::Lerp(Last.Z, Now.Z, T));
	bool bGoes = true;
	if (!A->GetCharacterMovement()->IsFalling())
	{
		float Z = 0.f;
		const float Feet = static_cast<float>(Now.Z) - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const bool bFloor = PeopleFloor(A, To, Feet, Z);
		if (bFloor) To.Z = FMath::Max(To.Z, static_cast<double>(Z));   // (on a stair his middle's step may be the lower one)
		// (nor does he slide along a person off an edge he was walking beside: only where his own way led over it already)
		else bGoes = !Out.bPushed && !PeopleFloor(A, Now, Feet, Z);
	}
	if (bGoes && LGSolid::SweepTo(A, To) > 0.98f) return;
	// (no way there: where he is, unless that is deeper in somebody than he was. Then back, he stood there)
	const FVector Is = A->GetActorLocation();
	for (int32 I = 0; I < Num; ++I)
	{
		const double Deep = FMath::Min(Near[I].Round, FVector2D::Distance(FVector2D(Last), FVector2D(Near[I].At.X, Near[I].At.Y))) - FVector2D::Distance(FVector2D(Is), FVector2D(Near[I].At.X, Near[I].At.Y));
		if (Deep > 0.5 && Rule.Stage(Near[I].Id) == 0) { LGSolid::SweepTo(A, Last); return; }
	}
}

// ================================================================ QA: he is walked at everybody, from four sides
#if !UE_BUILD_SHIPPING
struct FLGPeopleWalk
{
	enum class EDo : uint8 { Waits, Set, Walks, Over };
	struct FCase { TWeakObjectPtr<AActor> Who; int32 Id = 0, Side = 0; bool bAgain = false; };
	FString File, Lines;
	float At = 6.f, RangeM = 60.f, WaitS = 240.f;
	EDo Do = EDo::Waits;
	TArray<FCase> Cases;
	int32 Index = 0, Pass = 0, Fail = 0, Skipped = 0;
	float Played = 0.f, Clock = 0.f, Real = 0.f, Least = 0.f, TouchedAt = -1.f;
	FVector From = FVector::ZeroVector, Dir = FVector::ZeroVector;
	FVector2D Middle = FVector2D::ZeroVector;

	FLGPeopleWalk()
	{
		FParse::Value(LGLaunch::Line(), TEXT("devPeopleWalk="), File);
		FParse::Value(LGLaunch::Line(), TEXT("devPeopleWalkAt="), At);
		FParse::Value(LGLaunch::Line(), TEXT("devPeopleWalkRange="), RangeM);
		FParse::Value(LGLaunch::Line(), TEXT("devPeopleWalkWait="), WaitS);
	}
	void Say(ULGPeopleStop* C, const ULGPeopleStop::FPerson* P, int32 Side, const TCHAR* What, const FString& Why)
	{
		const FString Name = P ? C->NameOf(*P) : FString(TEXT("somebody gone"));
		Lines += FString::Printf(TEXT("%s\t%s\t%d\t%.0f\t%.2f\t%s\n"), What, *Name, Side, Least < 1e8f ? Least : -1.f, Clock, *Why);
		UE_LOG(LogLastGod, Log, TEXT("PeopleWalk: %s %s, side %d: %s"), What, *Name, Side, *Why);
		(FCString::Strcmp(What, TEXT("PASS")) == 0 ? Pass : FCString::Strcmp(What, TEXT("FAIL")) == 0 ? Fail : Skipped)++;
		FFileHelper::SaveStringToFile(Lines, *File);   // (a run that ends early leaves what it has)
	}
	void Aim(ALGCharacter* A) const
	{
		if (APlayerController* PC = Cast<APlayerController>(A->GetController())) PC->SetControlRotation(FRotator(-12.f, Dir.Rotation().Yaw, 0.f));
	}
	// a place he can stand on 1.9 m before and behind the person, and nothing but the person between them
	FString Lay(ULGPeopleStop* C, ALGCharacter* A, const PS::FBody& B, float FeetZ, float Yaw, int32 Side)
	{
		Dir = FRotator(0.f, Yaw + 90.f * Side, 0.f).Vector();
		const FVector Mid(B.At.X, B.At.Y, FeetZ);
		float Z0 = 0.f, Z1 = 0.f;
		From = Mid - Dir * 190.0;
		FVector To = Mid + Dir * 190.0;
		if (!PeopleFloor(A, From, FeetZ, Z0) || !PeopleFloor(A, To, FeetZ, Z1)) return TEXT("no level ground on both sides");
		From.Z = Z0 + 3.f;
		To.Z = Z1 + 3.f;
		if (LGSolid::Blocked(A, From) || LGSolid::Blocked(A, To) || !LGSolid::PathClear(A, From + FVector(0, 0, 12.f), To + FVector(0, 0, 12.f))) return TEXT("scenery in the way");
		for (ULGPeopleStop::FPerson& O : C->People)
		{
			PS::FBody Q;
			if (O.Id != B.Id && O.Who.IsValid() && C->Stands(O, 0.f, FeetZ, FeetZ + 190.f, Q) && FVector2D::Distance(FVector2D(From), FVector2D(Q.At.X, Q.At.Y)) < Q.Round + 5.0) return TEXT("somebody else stands there");
		}
		return FString();
	}
	void Tick(ULGPeopleStop* C, ALGCharacter* A, float Dt)
	{
		if (Do == EDo::Over) return;
		Real += Dt;
		A->SetImmune(1.f);
		const bool bPlays = !A->IsCinematic() && !A->IsMenuOpen() && !A->IsSeized() && !A->IsFallDying();
		if (!bPlays)
		{
			// (a scene of the story in between: that side again when it is over)
			if (Do == EDo::Walks) { A->BotMove(FVector2D::ZeroVector); Do = EDo::Set; }
			Clock = 0.f;
			Played = FMath::Min(Played, At - 1.f);
			if (Real < WaitS * 2.f) return;
			Index = MAX_int32;   // (too long a scene: what he has is what there is)
			Do = EDo::Set;
		}
		Played += Dt;
		const float Feet = static_cast<float>(A->GetActorLocation().Z) - A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (Do == EDo::Waits)
		{
			if (Played < At) return;
			TArray<TPair<double, const ULGPeopleStop::FPerson*>> Found;
			for (ULGPeopleStop::FPerson& P : C->People)
			{
				PS::FBody B;
				const AActor* W = P.Who.Get();
				const double D = W ? FVector::Dist2D(W->GetActorLocation(), A->GetActorLocation()) : 1e9;
				if (D > RangeM * 100.0 || FMath::Abs(W->GetActorLocation().Z - Feet) > 1500.0) continue;
				if (const float Own = static_cast<float>(W->GetActorLocation().Z); C->Stands(P, 0.f, Own, Own + 190.f, B)) Found.Add({ D, &P });
			}
			if (Found.Num() == 0 && Real < WaitS) return;
			Found.Sort([](const TPair<double, const ULGPeopleStop::FPerson*>& X, const TPair<double, const ULGPeopleStop::FPerson*>& Y) { return X.Key < Y.Key; });
			for (const TPair<double, const ULGPeopleStop::FPerson*>& F : Found) for (int32 S = 0; S < 4; ++S) Cases.Add({ F.Value->Who, F.Value->Id, S });
			UE_LOG(LogLastGod, Log, TEXT("PeopleWalk: %d people within %.0f m, lg.PeopleStop %d"), Found.Num(), RangeM, CVarPeopleStop.GetValueOnGameThread());
			Lines = TEXT("result\twho\tside\tleast_cm\tseconds\twhy\n");
			Do = EDo::Set;
			return;
		}
		if (!Cases.IsValidIndex(Index))
		{
			A->BotMove(FVector2D::ZeroVector);
			UE_LOG(LogLastGod, Log, TEXT("PeopleWalk: %d PASS, %d FAIL, %d sides skipped -> %s"), Pass, Fail, Skipped, *File);
			Lines += FString::Printf(TEXT("%s\tall\t-\t-\t-\t%d PASS, %d FAIL, %d skipped, lg.PeopleStop %d\n"), Fail == 0 && Pass > 0 ? TEXT("PASS") : TEXT("FAIL"), Pass, Fail, Skipped, CVarPeopleStop.GetValueOnGameThread());
			FFileHelper::SaveStringToFile(Lines, *File);
			Do = EDo::Over;
			FGenericPlatformMisc::RequestExit(false);
			return;
		}
		FCase& Now = Cases[Index];
		ULGPeopleStop::FPerson* P = C->People.FindByPredicate([&Now](const ULGPeopleStop::FPerson& Q) { return Q.Id == Now.Id; });
		PS::FBody B;
		const float Own = P && P->Who.IsValid() ? static_cast<float>(P->Who->GetActorLocation().Z) : 0.f;
		if (!P || !C->Stands(*P, 0.f, Own, Own + 190.f, B))
		{
			Least = 1e9f;
			A->BotMove(FVector2D::ZeroVector);
			Say(C, P, Now.Side, TEXT("SKIP"), TEXT("not there any more"));
			++Index;
			Do = EDo::Set;
			Clock = 0.f;
			return;
		}
		if (Do == EDo::Set)
		{
			if (Clock == 0.f)
			{
				Least = 1e9f;
				TouchedAt = -1.f;
				Middle = FVector2D(B.At.X, B.At.Y);
				const FString Why = Lay(C, A, B, Own, static_cast<float>(P->Who->GetActorRotation().Yaw), Now.Side);
				const FRotator Face(0.f, Dir.Rotation().Yaw, 0.f);
				if (!Why.IsEmpty() || !LGSolid::Place(A, From, &Face, 0.f)) { Say(C, P, Now.Side, TEXT("SKIP"), Why.IsEmpty() ? TEXT("no place to stand") : *Why); ++Index; return; }
				A->GetCharacterMovement()->StopMovementImmediately();
				A->FallFromHere();
				A->BotMove(FVector2D::ZeroVector);
			}
			Aim(A);
			if ((Clock += Dt) < 0.4f) return;
			Clock = 0.f;
			Do = EDo::Walks;
			return;
		}
		Clock += Dt;
		Aim(A);
		A->BotMove(FVector2D(0.f, 1.f));
		const FVector2D His(A->GetActorLocation()), Mid(B.At.X, B.At.Y);
		const float Far = static_cast<float>(FVector2D::Distance(His, Mid));
		Least = FMath::Min(Least, Far);
		if (TouchedAt < 0.f && Far < B.Round + 1.5) TouchedAt = Clock;
		const bool bBy = FVector2D::DotProduct(His - Mid, FVector2D(Dir)) > 60.0;
		const float Held = TouchedAt >= 0.f ? Clock - TouchedAt : 0.f;
		if (!bBy && Held < 4.f && Clock < 8.f) return;
		A->BotMove(FVector2D::ZeroVector);
		if (FVector2D::Distance(Mid, Middle) > 60.0) Say(C, P, Now.Side, TEXT("SKIP"), TEXT("walked away meanwhile"));
		else if (Least < 25.f) Say(C, P, Now.Side, TEXT("FAIL"), FString::Printf(TEXT("through the person, %.0f cm from the middle"), Least));
		else if (!bBy) Say(C, P, Now.Side, TEXT("FAIL"), FString::Printf(TEXT("held for %.1f s and not by"), Held));
		else Say(C, P, Now.Side, TEXT("PASS"), FString::Printf(TEXT("stopped at %.0f cm at the nearest, by after %.1f s"), Least, Held));
		++Index;
		Do = EDo::Set;
		Clock = 0.f;
	}
};
#endif

void ULGPeopleStop::After(ALGCharacter* InArin)
{
	ULGPeopleStop* C = PeopleRule.Get();
	if (!C || C->GetOwner() != InArin) return;
	if (C->bOn && !InArin->GetActorLocation().Equals(C->Last, 0.01)) C->Run(0.f);
#if !UE_BUILD_SHIPPING
	static FLGPeopleWalk Walk;
	if (!Walk.File.IsEmpty()) Walk.Tick(C, InArin, InArin->GetWorld()->GetDeltaSeconds());
#endif
}
