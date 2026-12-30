// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGForgeRuntime.h"

#include "Animation/AnimSequenceBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LGAnimInstance.h"
#include "LGAudio.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGLivingFireRuntime.h"
#include "LGTetherComponent.h"
#include "LastGod.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"

namespace Fg = LGCore::Forge;

static TAutoConsoleVariable<int32> CVarForge(TEXT("lg.Forge"), 1, TEXT("1.0.51, Chapter One: the raid's scene shows how the fire in Arin makes the chains and blades of his father's sword (LGCore/LGForge.h); 0: it ends on \"Go!\" and the sword goes up in 0.42 s of fire as play begins, as 1.0.50"), ECVF_Default);

namespace
{
	constexpr float WarmSeconds = 1.2f, Tiny = 0.0016f;
	const FName HandBones[] = { TEXT("hand_r"), TEXT("hand_l") };

	template <class C> C* ForgeAsset(const char* Path, FString& Missing)
	{
		const FString P = UTF8_TO_TCHAR(Path), Name = FPaths::GetBaseFilename(P);
		C* A = LoadObject<C>(nullptr, *FString::Printf(TEXT("%s.%s"), *P, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!A) Missing += (Missing.IsEmpty() ? TEXT("") : TEXT(", ")) + Name;
		return A;
	}

	template <class C> C* ForgePart(AActor* Owner, const TCHAR* Name, const USkeletalMeshComponent* Body)
	{
		C* P = NewObject<C>(Owner, Name);
		P->SetMobility(EComponentMobility::Movable);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetGenerateOverlapEvents(false);
		P->SetCanEverAffectNavigation(false);
		P->SetCastShadow(false);
		P->bAffectDynamicIndirectLighting = false;
		P->bAffectDistanceFieldLighting = false;
		P->LightingChannels = Body->LightingChannels;
		// (what takes a small thing away from between the lens and Arin, and what measures props for a weak phone, leave it alone)
		P->ComponentTags.Add(ULGLivingFire::StoryTag());
		return P;
	}
}

ULGForge::ULGForge()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UAnimSequenceBase* ULGForge::TakenClip()
{
	FString Missing;
	UAnimSequenceBase* A = CVarForge.GetValueOnGameThread() != 0 ? ForgeAsset<UAnimSequenceBase>(Fg::ClipTaken, Missing) : nullptr;
	if (!Missing.IsEmpty()) UE_LOG(LogLastGod, Warning, TEXT("Forge: %s is missing: the ash takes his father as 1.0.50 has it"), *Missing);
	return A && A->GetPlayLength() > 0.f ? A : nullptr;
}

ULGForge* ULGForge::Prepare(ALGCharacter* InArin)
{
	if (!InArin || CVarForge.GetValueOnGameThread() == 0) return nullptr;
	if (ULGForge* Have = InArin->FindComponentByClass<ULGForge>()) return Have->Drops ? Have : nullptr;
	ULGForge* F = NewObject<ULGForge>(InArin, TEXT("Forge"));
	F->Arin = InArin;
	F->Tethers = InArin->GetTethers();
	F->RegisterComponent();
	return F->Build() ? F : nullptr;
}

TArray<UStaticMeshComponent*> ULGForge::Parts() const
{
	return { Sword, Half[0], Half[1], Flow[0], Flow[1], Coil[0], Coil[1], Brand[0], Brand[1], Fist[0], Fist[1], Drops };
}

bool ULGForge::Build()
{
	// all of it or nothing: a scene with a hole in it is worse than the short one
	USkeletalMeshComponent* Body = Arin->GetMesh();
	FString Missing;
	ClipArin = ForgeAsset<UAnimSequenceBase>(Fg::ClipArin, Missing);
	ClipFather = ForgeAsset<UAnimSequenceBase>(Fg::ClipFather, Missing);
	const char* const Paths[] = { Fg::MeshSword, Fg::MeshHalfR, Fg::MeshHalfL, Fg::MeshFlow, Fg::MeshCoil, Fg::MeshBrand, Fg::MeshFist, Fg::MeshDrop };
	UStaticMesh* Mesh[UE_ARRAY_COUNT(Paths)];
	for (int32 I = 0; I < UE_ARRAY_COUNT(Paths); ++I) Mesh[I] = ForgeAsset<UStaticMesh>(Paths[I], Missing);
	USkeletalMesh* Skin = ForgeAsset<USkeletalMesh>(Fg::MeshVeins, Missing);
	if (!Body || !Tethers) Missing += TEXT(" (his body or his chains)");
	else for (const FName& H : HandBones) if (Body->GetBoneIndex(H) == INDEX_NONE) Missing += TEXT(" ") + H.ToString();
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogLastGod, Warning, TEXT("Forge: not shown, missing: %s. The raid's scene ends at %.1f s and the sword goes up in his fire"), *Missing, Fg::Begins);
		return false;
	}
	const auto Make = [this, Body](const TCHAR* Name, UStaticMesh* M)
	{
		UStaticMeshComponent* C = ForgePart<UStaticMeshComponent>(GetOwner(), Name, Body);
		C->SetStaticMesh(M);
		C->SetAbsolute(true, true, true);
		C->SetVisibility(false);
		C->RegisterComponent();
		return C;
	};
	Sword = Make(TEXT("ForgeSword"), Mesh[0]);
	for (int32 H = 0; H < 2; ++H)
	{
		const TCHAR* Side = H == 0 ? TEXT("R") : TEXT("L");
		Half[H] = Make(*FString::Printf(TEXT("ForgeHalf%s"), Side), Mesh[1 + H]);
		Flow[H] = Make(*FString::Printf(TEXT("ForgeFlow%s"), Side), Mesh[3]);
		Coil[H] = Make(*FString::Printf(TEXT("ForgeCoil%s"), Side), Mesh[4]);
		Brand[H] = Make(*FString::Printf(TEXT("ForgeBrand%s"), Side), Mesh[5]);
		Fist[H] = Make(*FString::Printf(TEXT("ForgeFist%s"), Side), Mesh[6]);
	}
	UInstancedStaticMeshComponent* D = ForgePart<UInstancedStaticMeshComponent>(GetOwner(), TEXT("ForgeDrops"), Body);
	D->SetStaticMesh(Mesh[7]);
	D->SetAbsolute(true, true, true);
	D->SetVisibility(false);
	D->RegisterComponent();
	for (int32 I = 0; I < Fg::Drops; ++I) D->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Tiny)), true);
	Drops = D;
	// the light under his skin: a thin skin of its own over his chest and arms, posed by his own bones
	Veins = ForgePart<USkeletalMeshComponent>(GetOwner(), TEXT("ForgeVeins"), Body);
	Veins->SetSkeletalMeshAsset(Skin);
	Veins->SetupAttachment(Body);
	Veins->RegisterComponent();
	Veins->SetLeaderPoseComponent(Body);
	Veins->bUseAttachParentBound = true;
	Veins->SetVisibility(false);
	// (each mesh came with its own metal and paint: that one, made to glow)
	for (UStaticMeshComponent* P : Parts()) Looks.Add(P->CreateDynamicMaterialInstance(0));
	Looks.Add(Veins->CreateDynamicMaterialInstance(0));
	// his hands first, then the chains, then this one's things on both
	Tethers->AddTickPrerequisiteComponent(this);
	AddTickPrerequisiteComponent(Body);
	UE_LOG(LogLastGod, Log, TEXT("Forge: everything is here (%.2f s of him, %.2f s of his father)"), ClipArin->GetPlayLength(), ClipFather->GetPlayLength());
	return true;
}

FVector ULGForge::Way(const Fg::V3& P) const
{
	return Arin->GetActorRightVector() * P.R + FVector::UpVector * P.U + Arin->GetActorForwardVector() * P.F;
}

FVector ULGForge::World(const Fg::V3& P) const
{
	FVector Feet = Arin->GetActorLocation();
	Feet.Z = Arin->GetMesh()->GetComponentLocation().Z;
	return Feet + Way(P) * 100.0;
}

// ---------------------------------------------------------------- the scene
void ULGForge::Open(const ALGChapterDirector* InDirector, ULGLivingFire* InFire)
{
	Close();
	Director = InDirector;
	Fire = InFire;
	// (the flames are drawn after his fists are placed: in the picture the fists part in, they stood 10 cm beside them)
	if (Fire) Fire->AddTickPrerequisiteComponent(this);
	bOpen = true;
	T = WasT = LeftAt = 0.0;
	for (bool& B : bCounted) B = false;
	WarmFor = WarmSeconds;
	// (no chain is on his arms in this scene before it is made)
	FLGForgeHands F;
	F.bWoundAway = F.bCuffsAway = true;
	Tethers->SetForge(F);
	After = Fg::EAfter::Burns;
	Tethers->HandsPlaced = [this]() { Hang(); };
	Tethers->AfterPlaced = [this]() { Place(); };
	SetComponentTickEnabled(true);
	Warm();
}

void ULGForge::Warm()
{
	// each of them drawn while nobody can see it, a point low in the picture and as dark as cold iron: what the graphics chip has to make
	// ready for a new metal it makes ready now
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
	const FRotator Look = Lens ? Lens->GetCameraRotation() : Arin->GetActorRotation();
	const FVector At = (Lens ? Lens->GetCameraLocation() : World({ 0.0, 1.0, 1.0 })) + Look.Vector() * 160.f - FRotationMatrix(Look).GetScaledAxis(EAxis::Z) * 22.f;
	const FVector Aside = FRotationMatrix(Look).GetScaledAxis(EAxis::Y);
	const TArray<UStaticMeshComponent*> All = Parts();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		const FTransform Spot(FQuat::Identity, At + Aside * (I - 6) * 1.5f, FVector(Tiny));
		if (All[I] == Drops) Drops->UpdateInstanceTransform(0, Spot, true, true, true); // (its many have places of their own)
		else All[I]->SetWorldTransform(Spot);
		All[I]->SetVisibility(true);
		if (Looks[I]) { Looks[I]->SetScalarParameterValue(TEXT("Behind"), 0.f); Looks[I]->SetScalarParameterValue(TEXT("Ahead"), 0.f); Looks[I]->SetScalarParameterValue(TEXT("KeepTo"), 1.f); }
	}
	Veins->SetRelativeScale3D(FVector(Tiny));
	Veins->SetVisibility(true);
	if (Looks.Last()) Looks.Last()->SetScalarParameterValue(TEXT("Strength"), 0.f);
}

void ULGForge::Step(double InT)
{
	if (!bOpen) return;
	WasT = T;
	T = InT;
	if (T < Fg::Begins) return;
	// the clip has him, by the scene's own second; play's own stance comes back under it at the very end
	if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Arin->GetMesh()->GetAnimInstance()))
	{
		Anim->Take.Reset();
		Anim->Take.Add(ClipArin, FMath::Clamp(static_cast<float>(T - Fg::Begins), 0.f, ClipArin->GetPlayLength()));
		Anim->TakeWeight = static_cast<float>(Fg::TakeWeight(T));
	}
	Arin->SetActorRotation(FRotator::ZeroRotator);
	Tethers->SetSceneFist(0, true);
	Tethers->SetSceneFist(1, true);
	for (const Fg::FSound& S : Fg::Sounds)
		if (Fg::Passed(S.At, FMath::Max(WasT, Fg::Begins - 1.0), T))
		{
			const FVector At = World(Fg::HeldAt(0, T));
			if (FCStringAnsi::Strcmp(S.Event, "surge") == 0) LGAudio::Event(this, TEXT("surge"), At, static_cast<float>(S.Loud), TEXT("the blades are born"));
			else LGAudio::Play(this, At, { TEXT("clank_0") }, static_cast<float>(S.Loud), 1.f);
		}
}

void ULGForge::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (CoolT >= 0.f)
	{
		// left in the middle: what he was given is still hot
		CoolT += DeltaTime;
		const Fg::FHands H = Fg::CoolsAt(CoolT, LeftAt);
		FLGForgeHands F;
		F.bGlows = true;
		F.Heat = static_cast<float>(H.BladeHeat);
		F.Red = static_cast<float>(H.Red);
		F.Own = static_cast<float>(H.Own);
		const float Left = 1.f - FMath::SmoothStep(0.f, static_cast<float>(Fg::Burn), CoolT);
		for (int32 I = 0; I < 2; ++I)
		{
			F.Lamp[I] = static_cast<float>(Fg::GlowMost * Fg::GlowAt(LeftAt)) * Left;
			F.LampAt[I] = Tethers->FistAt(I);
		}
		Tethers->SetForge(F);
		if (CoolT >= Fg::Burn) Close();
		return;
	}
	if (!bOpen) { SetComponentTickEnabled(false); return; }
	const ALGChapterDirector* D = Director.Get();
	// (the scene ended or was skipped after this frame's Step: he is as play has him in this very picture)
	if (!D || !D->InCutscene()) { Finish(); return; }
	if (T < Fg::Begins)
	{
		if (WarmFor > 0.f && (WarmFor -= DeltaTime) <= 0.f)
		{
			for (UStaticMeshComponent* P : Parts()) P->SetVisibility(false);
			Veins->SetVisibility(false);
		}
		else if (WarmFor > 0.f) Warm();
		return;
	}
	const Fg::FHands H = Fg::HandsAt(T);
	FLGForgeHands F;
	F.bGlows = true;
	F.bWoundAway = !H.bWound;
	F.bCuffsAway = F.bBladesAway = !H.bBlades;
	F.Heat = static_cast<float>(H.BladeHeat);
	F.Red = static_cast<float>(H.Red);
	F.Own = static_cast<float>(H.Own);
	F.bCarry = Fg::Stands(T);
	F.Turn = F.bCarry ? 1.f - static_cast<float>(Fg::TakeWeight(T)) : 1.f;
	F.LampReach = static_cast<float>(Fg::GlowReach) * 100.f;
	// (slow, and hardly to be seen: a flame's own breath, never a flicker)
	const double Breath = 1.0 + Fg::FlickerPart * FMath::Sin(2.0 * UE_DOUBLE_PI * Fg::FlickerHz * T);
	Tethers->SetClipHands(!F.bCarry);
	const FVector Front = Arin->GetActorForwardVector();
	for (int32 I = 0; I < 2; ++I)
	{
		FTransform Drawn;
		FVector Grip = Tethers->FistAt(I);
		Tethers->FistDrawn(I, Drawn, Grip);
		F.LampAt[I] = Grip + Front * 9.f;
		F.Lamp[I] = static_cast<float>(Fg::GlowMost * Fg::GlowAt(T) * Breath);
	}
	Tethers->SetForge(F);
}

void ULGForge::Hang()
{
	if (!bOpen || T < Fg::Begins) return;
	const Fg::FHands H = Fg::HandsAt(T);
	const FVector Down = FVector::DownVector, Front = Arin->GetActorForwardVector();
	for (int32 I = 0; I < 2; ++I)
	{
		FTransform Drawn;
		FVector Grip = Tethers->FistAt(I);
		const bool bFist = Tethers->FistDrawn(I, Drawn, Grip);
		if (!H.bHangs) { Tethers->HoldHead(I, false); continue; }
		const Fg::FCatch C = Fg::CatchAt(I, T);
		// the blade on its chain: under the fist, behind its movement; as the chain runs in it turns into the way it lies in the hand
		const FVector Swing = Way(Fg::SwingAt(I, T)) * 100.0;
		const FVector Out = Arin->GetActorRightVector() * (I == 0 ? 1.f : -1.f);
		const FVector Hang = (Down * 55.f + Swing).GetSafeNormal();
		// (his knuckles, from the first to the little finger: the way a blade lies in his hand; LGTetherComponent.cpp PlaceFists)
		const FVector Knuckles = bFist ? Drawn.TransformVector(FVector(0.0, -1.0, 0.0)).GetSafeNormal() : Hang;
		const FVector Lie = FMath::Lerp(Hang, Knuckles, C.In).GetSafeNormal(UE_SMALL_NUMBER, Down);
		// (its flat to the lens while it hangs, its edge ahead in the hand, as LGTetherComponent.cpp PlaceBrand carries it)
		const FVector Edge = FMath::Lerp(Out, Front * 0.906f + Out * 0.423f, C.Edge).GetSafeNormal();
		const FVector Ring = Grip + Lie * (C.Hang * 100.0);
		Tethers->SetHaul(I, 1.f, static_cast<float>(H.Red) * 0.6f);
		Tethers->SetRein(I, { Grip, Grip, Ring }, Edge, Lie);
		Tethers->HoldHead(I, true, Ring);
	}
}

void ULGForge::Tell(UMaterialInstanceDynamic* M, const Fg::FLook& L) const
{
	if (!M) return;
	M->SetScalarParameterValue(TEXT("Front"), static_cast<float>(L.Front));
	M->SetScalarParameterValue(TEXT("Clock"), static_cast<float>(T - Fg::Begins));
	M->SetScalarParameterValue(TEXT("Soft"), static_cast<float>(L.Soft));
	M->SetScalarParameterValue(TEXT("Tail"), static_cast<float>(L.Tail));
	M->SetScalarParameterValue(TEXT("Stay"), static_cast<float>(L.Stay));
	M->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(L.Strength));
	M->SetScalarParameterValue(TEXT("Behind"), static_cast<float>(L.Behind));
	M->SetScalarParameterValue(TEXT("Ahead"), static_cast<float>(L.Ahead));
	M->SetScalarParameterValue(TEXT("KeepFrom"), static_cast<float>(L.KeepFrom));
	M->SetScalarParameterValue(TEXT("KeepTo"), static_cast<float>(L.KeepTo));
	M->SetScalarParameterValue(TEXT("Run"), static_cast<float>(L.Run));
}

void ULGForge::Place()
{
	if (!bOpen || T < Fg::Begins) return;
	FTransform FistAt[2], WoundAt[2];
	FVector Grip[2] = { World(Fg::HeldAt(0, T)), World(Fg::HeldAt(1, T)) };
	bool bFist[2], bWound[2];
	for (int32 I = 0; I < 2; ++I) { bFist[I] = Tethers->FistDrawn(I, FistAt[I], Grip[I]); bWound[I] = Tethers->WoundDrawn(I, WoundAt[I]); }
	const FVector Right = Arin->GetActorRightVector();
	const auto Laid = [this, &Right](int32 Which, const FVector& At) { return FTransform(FRotationMatrix::MakeFromXZ(Way(Fg::BladeWay(Which, T)), Right).ToQuat(), At); };
	const auto Show = [](USceneComponent* C, bool bOn, const FTransform& At)
	{
		if (bOn) C->SetWorldTransform(At);
		if (C->IsVisible() != bOn) C->SetVisibility(bOn);
	};
	const Fg::FHands H = Fg::HandsAt(T);
	const FTransform Whole = Laid(2, Grip[1]);
	// his father's own sword until the steel can glow: laid as the other one will lie, so that nothing turns when they change
	if (UStaticMeshComponent* S = Arin->GetFatherSword(); S && T < Fg::PartsFrom) S->SetWorldTransform(FTransform(Whole.GetRotation(), Whole.GetLocation(), FVector::OneVector));
	const TArray<UStaticMeshComponent*> All = Parts();
	const auto Do = [&](int32 I, Fg::EPiece Piece, bool bPlaced, const FTransform& At)
	{
		const Fg::FLook L = Fg::LookAt(Piece, T);
		Show(All[I], L.bShown && bPlaced, At);
		if (L.bShown) Tell(Looks[I], L);
	};
	Do(0, Fg::EPiece::Sword, true, Whole);
	for (int32 I = 0; I < 2; ++I)
	{
		// (at the seam both halves lie where the sword lay, but each is in its own fist from that picture on: Forge::HalfOff)
		Do(1 + I, Fg::EPiece::Half, true, Laid(I, Grip[I] + Way(Fg::HalfOff(I, T)) * 100.0));
		Do(3 + I, Fg::EPiece::Flow, bWound[I], WoundAt[I]);
		Do(5 + I, Fg::EPiece::Coil, bWound[I], WoundAt[I]);
		Do(7 + I, Fg::EPiece::Brand, H.bChains, Tethers->BrandTransform(I));
		Do(9 + I, Fg::EPiece::Fist, bFist[I], FistAt[I]);
	}
	const Fg::FLook V = Fg::LookAt(Fg::EPiece::Veins, T);
	if (V.bShown) { Veins->SetRelativeScale3D(FVector::OneVector); Tell(Looks.Last(), V); }
	if (Veins->IsVisible() != V.bShown) Veins->SetVisibility(V.bShown);
	bool bFalls = false;
	for (int32 I = 0; I < Fg::Drops; ++I)
	{
		const Fg::FDrop D = Fg::DropAt(I, T);
		bFalls |= D.bSeen;
		Drops->UpdateInstanceTransform(I, FTransform(FRotationMatrix::MakeFromX(-Way(D.Way)).ToQuat(), World(D.At), D.bSeen ? FVector(D.Size * D.Long, D.Size, D.Size) : FVector(0.0001)), true, I == Fg::Drops - 1, true);
	}
	if (bFalls && Looks[11]) { Fg::FLook L; L.Front = 2.0; L.Behind = 1.1; Tell(Looks[11], L); }
	if (Drops->IsVisible() != bFalls) Drops->SetVisibility(bFalls);
	Fists(Fg::FlameTall(T), Grip);
	Count();
}

void ULGForge::Fists(double Tall, const FVector (&Grip)[2])
{
	// four tongues of the living fire at each fist (one fire, one draw for each of its colours)
	if (!Fire) return;
	using LGCore::LivingFire::EFlame;
	struct FTongueOf { double R, U, F, Tall; EFlame Colour; };
	static const FTongueOf Of[] = { { 0.0, 1.0, 1.0, 1.0, EFlame::Body }, { 3.2, -1.0, 0.5, 0.72, EFlame::Red }, { -3.0, -1.0, 1.5, 0.66, EFlame::Red }, { 0.6, 0.5, 4.0, 0.55, EFlame::Heart } };
	std::vector<LGCore::LivingFire::FLick> Now;
	int32 Own = 0;
	for (const FVector& At : Grip)
		for (const FTongueOf& O : Of)
			Now.push_back(ULGLivingFire::Tongue(Grip[1], At + Way({ O.R, O.U, O.F }), FVector::UpVector, static_cast<float>(Tall * O.Tall), 0.8f, O.Colour, Own++));
	Fire->Say(Grip[1], MoveTemp(Now));
}

void ULGForge::Finish()
{
	// the scene has let go of him. What he holds from this picture on: Forge::AfterAt
	const bool bBegun = HasBegun();
	After = Fg::AfterAt(T, bBegun);
	LeftAt = T;
	for (UStaticMeshComponent* P : Parts()) P->SetVisibility(false);
	Veins->SetVisibility(false);
	if (Fire) { const FVector At[2] = { Tethers->FistAt(0), Tethers->FistAt(1) }; Fists(0.0, At); }
	if (!bBegun) { Close(); return; }
	for (int32 I = 0; I < 2; ++I) { Tethers->HoldHead(I, false); Tethers->SetHaul(I); Tethers->SetSceneFist(I, false); }
	Tethers->SetClipHands(false);
	if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Arin->GetMesh()->GetAnimInstance())) { Anim->TakeWeight = 0.f; Anim->Take.Reset(); }
	UE_LOG(LogLastGod, Log, TEXT("Forge: left at %.2f s: %s"), T, After == Fg::EAfter::Burns ? TEXT("the sword goes up in his fire") : After == Fg::EAfter::Cools ? TEXT("he has the chains, still hot") : TEXT("he stands with the chains"));
	bOpen = false;
	Tethers->HandsPlaced = nullptr;
	Tethers->AfterPlaced = nullptr;
	Tethers->SetForge(FLGForgeHands());
	if (After == Fg::EAfter::Burns)
	{
		// (the sword is in his hand still: ULGFatherBody::TickSword burns it from the next picture on)
		Arin->bFatherSwordShown = true;
		if (UStaticMeshComponent* S = Arin->GetFatherSword()) S->SetVisibility(true);
		Tethers->SetSceneFist(1, true);
		SetComponentTickEnabled(false);
		return;
	}
	Arin->bFatherSwordShown = false;
	if (UStaticMeshComponent* S = Arin->GetFatherSword()) S->SetVisibility(false);
	Arin->SceneHands(false);
	if (After == Fg::EAfter::Cools)
	{
		CoolT = 0.f;
		const Fg::FHands H = Fg::CoolsAt(0.0, LeftAt);
		FLGForgeHands F;
		F.bGlows = true;
		F.Heat = static_cast<float>(H.BladeHeat);
		F.Red = static_cast<float>(H.Red);
		F.Own = static_cast<float>(H.Own);
		Tethers->SetForge(F);
	}
	else SetComponentTickEnabled(false);
}

void ULGForge::Close()
{
	bOpen = false;
	CoolT = -1.f;
	if (Tethers) { Tethers->SetForge(FLGForgeHands()); Tethers->HandsPlaced = nullptr; Tethers->AfterPlaced = nullptr; }
	SetComponentTickEnabled(false);
}

void ULGForge::Count()
{
	// once in each of its four pictures: what is drawn of it, and that nothing of it was taken away for the lens
	static const double At[] = { 33.0, 34.6, 35.9, 37.0 };
	for (int32 I = 0; I < 4; ++I)
	{
		if (bCounted[I] || T < At[I]) continue;
		bCounted[I] = true;
		if (T > At[I] + 0.4) continue;
		FString Seen;
		for (const UStaticMeshComponent* P : Parts()) if (P->IsVisible() && !P->bHiddenInGame) Seen += TEXT(" ") + P->GetName();
		if (Veins->IsVisible()) Seen += TEXT(" ForgeVeins");
		const Fg::FCost C = Fg::CostAt(T);
		const UStaticMeshComponent* S = Arin->GetFatherSword();
		UE_LOG(LogLastGod, Log, TEXT("Forge: %.2f s, kept shot %d: drawn%s; Arin %s, his body %s, the sword %s, chains %s; %d draws and %d triangles more than the picture without it"), T, Director.IsValid() ? Director->KeptShot() : -1, *Seen,
			Arin->IsHidden() ? TEXT("HIDDEN") : TEXT("there"), Arin->GetMesh()->IsVisible() ? TEXT("there") : TEXT("HIDDEN"), S && S->IsVisible() ? TEXT("in his hands") : TEXT("gone"), Fg::HandsAt(T).bChains ? TEXT("in his hands") : TEXT("not yet"), C.Draws, C.Triangles);
	}
}
