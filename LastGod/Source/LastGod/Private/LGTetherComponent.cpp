// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGTetherComponent.h"
#include "LGFlamesRuntime.h"
#include "LastGod.h"
#include "LGShopRuntime.h"

#include "LGAnimInstance.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGCore/LGForge.h"
#include "LGCore/LGFrameBudget.h"
#include "LGCore/LGMark.h"
#include "LGCameraGuard.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"
#include "AnimationRuntime.h"
#include "Engine/PostProcessVolume.h"
#include "Components/CapsuleComponent.h"

static TAutoConsoleVariable<int32> CVarChainRest(TEXT("lg.ChainRest"), 1, TEXT("1: a chain draws the links it shows and none it doesn't, and an empty trail isn't built anew every frame; 0: as before 1.0.50, to measure one against the other"));

namespace
{
	// A mesh's longest axis (signed toward the side that reaches furthest from its origin) and its thinnest axis.
	void MeshAxes(const UStaticMesh* Mesh, FVector& Long, FVector& Flat)
	{
		if (!Mesh) return;
		const FBox B = Mesh->GetBoundingBox();
		const FVector Ext = B.GetSize();
		const int32 L = Ext.X >= Ext.Y && Ext.X >= Ext.Z ? 0 : Ext.Y >= Ext.Z ? 1 : 2;
		const int32 F = Ext.X <= Ext.Y && Ext.X <= Ext.Z ? 0 : Ext.Y <= Ext.Z ? 1 : 2;
		Long = FVector::ZeroVector;
		Long[L] = FMath::Abs(B.Max[L]) >= FMath::Abs(B.Min[L]) ? 1.f : -1.f;
		Flat = FVector::ZeroVector;
		Flat[F == L ? (L + 1) % 3 : F] = 1.f;
	}

	// v12: the third axis (neither long nor flat), signed toward the side that reaches furthest: the Cinder Brand's
	// cutting edge (15 cm out on the edge side, 7 on the barb's)
	FVector MeshThird(const UStaticMesh* Mesh, const FVector& Long, const FVector& Flat)
	{
		if (!Mesh) return FVector::RightVector;
		const FBox B = Mesh->GetBoundingBox();
		int32 T = 0;
		for (int32 K = 0; K < 3; ++K)
			if (FMath::IsNearlyZero(Long[K]) && FMath::IsNearlyZero(Flat[K])) T = K;
		FVector E = FVector::ZeroVector;
		E[T] = FMath::Abs(B.Max[T]) >= FMath::Abs(B.Min[T]) ? 1.f : -1.f;
		return E;
	}

	// a trail or the sparks with nothing to show: emptied once. Emptying one that is empty costs as much as a full one,
	// its collision and its picture built anew, and it was done to all three in every frame of the game
	void ClearShape(UProceduralMeshComponent* P)
	{
		if (P->GetNumSections() > 0 || CVarChainRest.GetValueOnGameThread() == 0) P->ClearAllMeshSections();
	}

	// a rotation taking the mesh's (Long, Flat) frame onto (Dir, Up)
	FQuat Frame(const FVector& Long, const FVector& Flat, const FVector& Dir, const FVector& Up)
	{
		const FMatrix From = FRotationMatrix::MakeFromXZ(Long, Flat);
		const FMatrix To = FRotationMatrix::MakeFromXZ(Dir, Up);
		return (From.Inverse() * To).ToQuat();
	}

	// v12: a rotation taking the mesh's long axis onto Dir and its edge axis onto Edge (made square to Dir), the third
	// axis following by the same hand
	FQuat FrameEdge(const FVector& Long, const FVector& Edge, const FVector& Dir, const FVector& EdgeTo)
	{
		const FVector E0 = (Edge - Long * FVector::DotProduct(Edge, Long)).GetSafeNormal();
		const FVector E1 = (EdgeTo - Dir * FVector::DotProduct(EdgeTo, Dir)).GetSafeNormal();
		const FMatrix From(Long, E0, FVector::CrossProduct(Long, E0), FVector::ZeroVector);
		const FMatrix To(Dir, E1, FVector::CrossProduct(Dir, E1), FVector::ZeroVector);
		return (From.GetTransposed() * To).ToQuat();
	}

	// a direction square to Dir: V's part across it, else Fallback's
	FVector Across(const FVector& Dir, const FVector& V, const FVector& Fallback)
	{
		FVector A = V - Dir * FVector::DotProduct(V, Dir);
		if (A.SizeSquared() < 1e-4f) A = Fallback - Dir * FVector::DotProduct(Fallback, Dir);
		if (A.SizeSquared() < 1e-4f) A = FVector::CrossProduct(Dir, FVector::RightVector);
		return A.GetSafeNormal();
	}

	template <typename T>
	T* LoadFirst(std::initializer_list<const TCHAR*> Paths)
	{
		for (const TCHAR* P : Paths)
			if (T* Found = LoadObject<T>(nullptr, P)) return Found;
		return nullptr;
	}

	// v12 heat (blade-spec 2.5): carried 0.35, winding up 0.7, thrown 1, Ash Fury 1.6
	constexpr float HeatCarried = 0.35f, HeatWindup = 0.7f;
	// the coil: 3 cm above the wrist to 4 cm below the elbow, radius 5.8 -> 6.6 cm; the coil's links sit at 0.05 heat
	constexpr float CoilFromWrist = 3.f, CoilBelowElbow = 4.f, CoilR0 = 5.8f, CoilR1 = 6.6f, CoilHeat = 0.05f;

	// The blade's look: a near-black brand, a red-orange-gold edge, a glowing vent, and only the end of the chain warm.
	// The older look (copper-brown brand, a pale vent, the whole thrown chain lit orange) comes back with lg.BladeLook
	// 0, for a side-by-side
	TAutoConsoleVariable<int32> CVarBladeLook(TEXT("lg.BladeLook"), 1, TEXT("1: UE-1 blade look (near-black brand, red-orange-gold edge, glowing vent, only the chain's last 1.2 m warm), 0: round 4's"));
	TAutoConsoleVariable<float> CVarEdgeGain(TEXT("lg.BrandEdgeGain"), 1.f, TEXT("UE-1: the hot edge band's brightness (1: as tuned)"));
	TAutoConsoleVariable<float> CVarVentGain(TEXT("lg.BrandVentGain"), 1.f, TEXT("UE-1: the vent core's brightness (1: as tuned)"));
	TAutoConsoleVariable<float> CVarChainHot(TEXT("lg.ChainHotGain"), 1.6f, TEXT("UE-1: M_ChainIron's HotIntensity (round 4: 3)"));
	TAutoConsoleVariable<float> CVarChainFloor(TEXT("lg.ChainWarmFloor"), 0.02f, TEXT("UE-1: the thrown chain's warmth past its hot last 1.2 m (round 4: 0.15)"));
	TAutoConsoleVariable<float> CVarGrip(TEXT("lg.Grip"), -1.f, TEXT("UE-1 QA: the fist's curl while the tethers are carried (-1: the default)"));
	TAutoConsoleVariable<float> CVarGripSign(TEXT("lg.GripSign"), 0.f, TEXT("UE-1 QA: which side of the hand the fingers curl to (0: the default, 1 / -1 to force)"));
	// (blade spec v2): the starting settings, scaled by these until the section 13 checks pass (section 14's table)
	TAutoConsoleVariable<float> CVarR8Edge(TEXT("lg.R8EdgeGain"), 0.5f, TEXT("Round 8: the brand edge band's emissive scale against spec v2 6.2"));
	TAutoConsoleVariable<float> CVarR8Vent(TEXT("lg.R8VentGain"), 0.6f, TEXT("Round 8: the vent's emissive scale against spec v2 6.3"));
	TAutoConsoleVariable<float> CVarR8ChainHot(TEXT("lg.R8ChainHot"), 1.1f, TEXT("Round 8: M_ChainIron's HotIntensity against spec v2 7 (no x0.3)"));
	TAutoConsoleVariable<float> CVarR8Body(TEXT("lg.R8BodyEmber"), 4.f, TEXT("Round 8: the brand body's faint ember (x 0.04 #FF4A10) against spec v2 6.1 (the maroon read black at 1)"));
	TAutoConsoleVariable<float> CVarR8Spark(TEXT("lg.R8SparkGain"), 2.0f, TEXT("Round 8: the hit sparks', embers' and tip streak's emissive gain"));
	TAutoConsoleVariable<float> CVarR8Glove(TEXT("lg.R8GloveGain"), 0.9f, TEXT("Round 8: the glove leather's colour scale against spec v2 5.3 (tuned in section 14)"));
	TAutoConsoleVariable<int32> CVarR8GloveMat(TEXT("lg.R8GloveMat"), 0, TEXT("Round 8: the glove's material: 1 Arin's leather tinted to #33261D (textured), 0 a flat #33261D"));
	TAutoConsoleVariable<float> CVarR8GloveWarm(TEXT("lg.R8GloveWarm"), 1.f, TEXT("Round 8: the flat glove's warmth against spec v2 5.3 (the snow's blue sky in its sheen read grey: 1 = red x1.5, green x0.95, blue x0.45, specular 0.15)"));
	// the brand's body lit as maroon iron (round 8's ember x4 over a 0.55 metal drew it a flat, unshaded cherry red)
	// with its ring, grip bands and guard in iron (they share the body's slot: M_BrandIronR9 tells them apart along the
	// brand), the chain's rust lifted out of black, its hot links saturated orange
	TAutoConsoleVariable<float> CVarR9Body(TEXT("lg.R9BodyEmber"), 0.3f, TEXT("Round 9: the brand body's faint ember (x 0.04 #FF4A10) against spec v2 6.1"));
	TAutoConsoleVariable<float> CVarR9BodyLift(TEXT("lg.R9BodyLift"), 2.5f, TEXT("Round 9: the brand body's maroon albedo scale (a dielectric #3A120C read near-black in the snow light)"));
	TAutoConsoleVariable<float> CVarR9BodyGlow(TEXT("lg.R9BodyGlow"), 2.4f, TEXT("Round 9: the brand body's own maroon glow (sRGB 48, 16, 17 as emissive): the lit maroon went black in shade, median (5-15, 0, 0-4)"));
	TAutoConsoleVariable<float> CVarR9ChainLift(TEXT("lg.R9ChainLift"), 6.f, TEXT("Round 9: the chain's rust albedo scale against spec v2 8 (cold links R 35-80)"));
	TAutoConsoleVariable<float> CVarR9ChainHot(TEXT("lg.R9ChainHot"), 2.2f, TEXT("Round 9: M_ChainIron's HotIntensity against spec v2 7 (240, 135, 45)"));
	// (lg.R10): what round 9 left
	TAutoConsoleVariable<float> CVarR10ChainLift(TEXT("lg.R10ChainLift"), 3.f, TEXT("Round 10: the chain's rust #3B2C24 albedo scale (dielectric, rough: round 9's sheen took the grey sky)"));
	TAutoConsoleVariable<float> CVarR10ChainCold(TEXT("lg.R10ChainCold"), 0.07f, TEXT("Round 10: every link's least heat, a faint rust glow (spec v2 8: cold links R 35-80, R >= B + 10; round 9's read (0-27, 2-24, 5-22) in shade)"));
	TAutoConsoleVariable<float> CVarR10ChainHot(TEXT("lg.R10ChainHot"), 1.6f, TEXT("Round 10: M_ChainIron's HotIntensity (round 9's 2.2 tone-mapped the first eight links to one flat peach)"));
	TAutoConsoleVariable<float> CVarR10ChainPow(TEXT("lg.R10ChainPow"), 1.8f, TEXT("Round 10: the warm curve's power over spec v2 7's (1 - d / 1.2)^2.2, so the orange fades to rust over about ten links"));
	TAutoConsoleVariable<float> CVarR10Spark(TEXT("lg.R10SparkGain"), 0.4f, TEXT("Round 10: the sparks', embers' and tip streak's emissive gain (round 9's 2 burned them white)"));
	TAutoConsoleVariable<float> CVarR10FitLift(TEXT("lg.R10FitLift"), 2.2f, TEXT("Round 10: the brand's iron fittings #4A4440 albedo scale (at metal 0.85 the guard and ring read black)"));
	TAutoConsoleVariable<float> CVarR10GripLift(TEXT("lg.R10GripLift"), 2.4f, TEXT("Round 10: the rawhide grip #6B4A2E albedo scale (it read black in shade)"));
	// (lg.R11): round 10 put the brands on the people's lighting channel, whose 14-lux rim rides Arin's play
	// camera; from any other lens (the blade shots, the cutscenes) it is a frontal key and burned the maroon pink-lilac.
	// The brands now have their own key from the viewer's side, in every view
	TAutoConsoleVariable<float> CVarR11BrandKey(TEXT("lg.R11BrandKey"), 0.6f, TEXT("Round 11: the brands' key and fill, as a share of the area's people key and fill (Look*.json CharLights), turned against whatever lens the player sees through as the people's are turned against the play camera (channel 2: the brands and chain only)"));
	TAutoConsoleVariable<float> CVarR11BrandRim(TEXT("lg.R11BrandRim"), 0.f, TEXT("Round 11: the brands' rim, as a share of the area's people rim, shining back at whatever lens the player sees through from beyond the brand (the people's rim does that only for the play camera)"));
	TAutoConsoleVariable<float> CVarR11KeyMin(TEXT("lg.R11BrandKeyMin"), 1.5f, TEXT("Round 11: the brands' key at least this many lux (an area whose look turns the people key off)"));
	TAutoConsoleVariable<float> CVarR11FitLift(TEXT("lg.R11FitLift"), 2.2f, TEXT("Round 11: the brand's iron fittings #4A4440 albedo scale under the brand key"));
	TAutoConsoleVariable<float> CVarR11GripLift(TEXT("lg.R11GripLift"), 2.4f, TEXT("Round 11: the rawhide grip #6B4A2E albedo scale under the brand key"));
	TAutoConsoleVariable<float> CVarR11CoilHeat(TEXT("lg.R11CoilHeat"), 0.015f, TEXT("Round 11: the carried coil's heat (round 10's 0.07 glowed orange in cutscenes and close shots; at 0 it read black in shade)"));
	TAutoConsoleVariable<int32> CVarTethersV2(TEXT("lg.TethersV2"), 1, TEXT("The rebuilt brands, link, cuff and the forearm's wound coil from /Game/Tethers/V2 (0: the 1.0.39 meshes and the instanced coil). Read when he is spawned"));
	TAutoConsoleVariable<float> CVarR11CoilWrap(TEXT("lg.R11CoilWrap"), 5.0f, TEXT("Round 11: the forearm's leather wrap radius, cm (round 10's 6.1 stood 1.6 cm off a 9 cm forearm)"));
	TAutoConsoleVariable<float> CVarR11CoilFlat(TEXT("lg.R11CoilFlat"), 5.9f, TEXT("Round 11: the flat links' centres off the forearm's axis, cm (on the wrap)"));
	TAutoConsoleVariable<float> CVarR11CoilStand(TEXT("lg.R11CoilStand"), 4.9f, TEXT("Round 11: the standing links' centres off the forearm's axis, cm (their inner half in the wrap)"));
	TAutoConsoleVariable<float> CVarR11CoilLean(TEXT("lg.R11CoilLean"), 40.f, TEXT("Round 11: the standing links' lean off the radial, degrees (0 stands them straight out; spec 8 turns each link 90 degrees from the last, spec 5.2 keeps the coil 13-16 cm across)"));
	TAutoConsoleVariable<float> CVarR11CuffGap(TEXT("lg.R11CuffGap"), 7.f, TEXT("Round 11: the bare iron cuff's length between the coil's last turn and 4 cm below the elbow, cm (spec 5.2: 7)"));
	TAutoConsoleVariable<float> CVarR11FistScale(TEXT("lg.R11FistScale"), 1.f, TEXT("Round 11: the authored fist's size against the hand (wrist to knuckles)"));
	TAutoConsoleVariable<int32> CVarR11FistLog(TEXT("lg.R11FistLog"), 0, TEXT("Round 11 QA: log the fist's frame against the brand's grip"));
	TAutoConsoleVariable<float> CVarR8Splay(TEXT("lg.R8Splay"), 27.f, TEXT("Round 8: the carried brand's outward splay in degrees (spec v2 3.2: 24, up to 33 if the left brand fails at s72)"));
	inline FLinearColor Lin(int32 R, int32 G, int32 B) { return FLinearColor(FColor(R, G, B)); }
	inline FLinearColor Rgb(const float (&V)[3]) { return FLinearColor(V[0], V[1], V[2]); }
	// the blades' glow, magenta sRGB #FF3CDC (linear 1.0, 0.045, 0.716, hue about 304 degrees); the hottest core
	// toward pink-white
	const FLinearColor BladeMagenta(1.f, 0.045f, 0.716f);
	const FLinearColor BladeEdgeGlow(2.4f, 0.11f, 1.72f);
	const FLinearColor BladeVentGlow(3.0f, 0.62f, 2.45f);
	const FLinearColor BladeTrailCore(1.f, 0.62f, 0.95f);
	// the trail's and fan's ember colours as M_EmberTrail / M_EmberFan were built (Scripts/build_materials.py)
	const FLinearColor EmberTrailCore(1.f, 0.78f, 0.45f), EmberTrailHalo(1.f, 0.26f, 0.04f), EmberFan(1.f, 0.3f, 0.05f);
	constexpr float HotReach = 120.f; // cm: the thrown chain's hot end (blade-spec 2.5)
	// a link reads as glowing at an emissive of 0.3 (the QA's measure)
	constexpr float WarmEmissive = 0.3f;
}

ULGTetherComponent::ULGTetherComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork; // after the animation, so the hand sockets are this frame's
	HandSockets[0] = TEXT("hand_r");
	HandSockets[1] = TEXT("hand_l");
	LowerArmBones[0] = TEXT("lowerarm_r");
	LowerArmBones[1] = TEXT("lowerarm_l");
}

USkeletalMeshComponent* ULGTetherComponent::Body() const
{
	const ACharacter* C = Cast<ACharacter>(GetOwner());
	return C ? C->GetMesh() : nullptr;
}

FVector ULGTetherComponent::HandLocation(int32 Hand) const
{
	const USkeletalMeshComponent* Mesh = Body();
	if (Mesh && Mesh->DoesSocketExist(HandSockets[Hand])) return Mesh->GetSocketLocation(HandSockets[Hand]);
	const AActor* Owner = GetOwner();
	return Owner->GetActorLocation() + Owner->GetActorRightVector() * (Hand == 0 ? 30.f : -30.f) + FVector(0, 0, 20.f);
}

bool ULGTetherComponent::Forearm(int32 Hand, FVector& Wrist, FVector& Elbow) const
{
	const USkeletalMeshComponent* Mesh = Body();
	if (!Mesh || !Mesh->DoesSocketExist(HandSockets[Hand])) return false;
	Wrist = Mesh->GetSocketLocation(HandSockets[Hand]);
	FName Arm = LowerArmBones[Hand];
	if (Mesh->GetBoneIndex(Arm) == INDEX_NONE) Arm = Mesh->GetParentBone(HandSockets[Hand]);
	if (Arm.IsNone() || Mesh->GetBoneIndex(Arm) == INDEX_NONE) return false;
	Elbow = HandBone(Mesh, Arm);
	return FVector::DistSquared(Wrist, Elbow) > 25.f;
}

void ULGTetherComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	// (the link with its faces turned outward: every face of SM_ChainLink winds inward, so it was lit from inside
	// and drew near-black)
	if (CVarTethersV2.GetValueOnGameThread() != 0)
	{
		auto V2 = [](const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); };
		if (!LinkMesh) LinkMesh = V2(TEXT("/Game/Tethers/V2/SM_ChainLinkR9.SM_ChainLinkR9"));
		if (!BrandMesh) { BrandMesh = V2(TEXT("/Game/Tethers/V2/SM_Brand.SM_Brand")); bBrandV2 = BrandMesh != nullptr; }
		if (!CuffMesh) CuffMesh = V2(TEXT("/Game/Tethers/V2/SM_TetherCuff.SM_TetherCuff"));
		CoilMesh = V2(TEXT("/Game/Tethers/V2/SM_TetherCoil.SM_TetherCoil"));
		UE_LOG(LogLastGod, Log, TEXT("Tethers V2: brand %d, link %s, cuff %s, coil %d"), bBrandV2, LinkMesh ? *LinkMesh->GetPathName() : TEXT("-"), CuffMesh ? *CuffMesh->GetPathName() : TEXT("-"), CoilMesh != nullptr);
	}
	if (!LinkMesh && LGUE3::R9On()) LinkMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Tethers/SM_ChainLinkR9.SM_ChainLinkR9"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!LinkMesh) LinkMesh = LoadFirst<UStaticMesh>({ TEXT("/Game/Tethers/SM_ChainLink.SM_ChainLink"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder") });
	if (!BrandMesh) BrandMesh = LoadFirst<UStaticMesh>({ TEXT("/Game/Tethers/SM_Brand.SM_Brand"), TEXT("/Engine/BasicShapes/Cone.Cone") });
	if (!CuffMesh) CuffMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Tethers/SM_TetherCuff.SM_TetherCuff"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	// loop 43: the iron material itself (v12: its heat is each link's own custom data, not one colour for the chain)
	if (!ChainMaterial) ChainMaterial = LoadFirst<UMaterialInterface>({ TEXT("/Game/Materials/M_ChainIron.M_ChainIron"), TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial") });
	if (!BrandMaterial) BrandMaterial = LoadFirst<UMaterialInterface>({ TEXT("/Game/Materials/M_BrandEdge.M_BrandEdge"), TEXT("/Game/Materials/M_Ember.M_Ember"), TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial") });
	MeshAxes(LinkMesh, LinkLong, LinkFlat);
	MeshAxes(BrandMesh, BrandLong, BrandFlat);
	BrandEdge = MeshThird(BrandMesh, BrandLong, BrandFlat);
	if (CuffMesh)
	{
		FVector Long;
		MeshAxes(CuffMesh, Long, CuffAxis); // the cuff's thinnest extent is along its own axis (7 cm long, 11.6 across)
	}
	// v12: the Cinder Brand has its four slots (Iron, Edge, Vent, Grip)
	bCinderBrand = BrandMesh && BrandMesh->GetName() == TEXT("SM_Brand") && BrandMesh->GetStaticMaterials().Num() >= 4;
	const bool bForgedLinks = LinkMesh && LinkMesh->GetName().StartsWith(TEXT("SM_ChainLink"));
	if (!bForgedLinks) MaxLinks = Nodes - 1;
	if (!TrailMaterial) TrailMaterial = LoadFirst<UMaterialInterface>({ TEXT("/Game/Materials/M_EmberTrail.M_EmberTrail"), TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial") });
	if (!FanMaterial) FanMaterial = LoadFirst<UMaterialInterface>({ TEXT("/Game/Materials/M_EmberFan.M_EmberFan") });
	if (!EmberTrailSystem) EmberTrailSystem = LoadFirst<UNiagaraSystem>({ TEXT("/Game/VFX/NS_EmberTrail.NS_EmberTrail") });
	if (!HitSparksSystem) HitSparksSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_BrandSparks.NS_BrandSparks"), nullptr, LOAD_NoWarn | LOAD_Quiet);

	for (int32 H = 0; H < 2; ++H)
	{
		FChain& C = Chains[H];
		C.Pos.Init(HandLocation(H), Nodes);
		C.Prev = C.Pos;
		C.Turns = CoilTurns;

		Links[H] = NewObject<UInstancedStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherLinks%d"), H));
		Links[H]->SetStaticMesh(LinkMesh);
		Links[H]->NumCustomDataFloats = 1; // v12: each link's heat (M_ChainIron reads it)
		if (ChainMaterial) Links[H]->SetMaterial(0, ChainMaterial);
		ChainMids[H] = ChainMaterial && ChainMaterial->GetName() == TEXT("M_ChainIron") ? Links[H]->CreateDynamicMaterialInstance(0) : nullptr;
		Links[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// 400 links: shadows and distance fields cost more than they show
		Links[H]->SetCastShadow(false);
		Links[H]->bAffectDistanceFieldLighting = false;
		Links[H]->SetAbsolute(true, true, true);
		// (and lit by the brands' own key from the viewer, channel 2: in shade the cold rust read black)
		if (LGUE3::R11On()) Links[H]->LightingChannels.bChannel2 = true;
		Links[H]->RegisterComponent();
		for (int32 N = 0; N < MaxLinks; ++N) Links[H]->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.001f)));

		Brands[H] = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherBrand%d"), H));
		Brands[H]->SetStaticMesh(BrandMesh);
		if (bCinderBrand)
		{
			// the mesh carries M_BrandIron / M_BrandEdge / M_BrandVent / M_BrandGrip; the edge and the vent burn at this
			// brand's own heat
			EdgeMids[H] = Brands[H]->CreateDynamicMaterialInstance(1);
			VentMids[H] = Brands[H]->CreateDynamicMaterialInstance(2);
			// (the body slot's ring, bands and guard in iron, the blade maroon)
			// (the rebuilt brand keeps its own steel: its materials do not use the names this component paints by)
			if (LGUE3::R9On() && !bBrandV2)
				if (UMaterialInterface* IronR9 = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BrandIronR9.M_BrandIronR9"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Brands[H]->SetMaterial(0, IronR9);
			IronMids[H] = Brands[H]->CreateDynamicMaterialInstance(0);
		}
		else if (BrandMesh && BrandMesh->GetStaticMaterials().Num() >= 2)
		{
			if (ChainMaterial) Brands[H]->SetMaterial(0, ChainMaterial);
			if (BrandMaterial) Brands[H]->SetMaterial(1, BrandMaterial);
		}
		else if (BrandMaterial) Brands[H]->SetMaterial(0, BrandMaterial);
		Brands[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Brands[H]->bAffectDistanceFieldLighting = false;
		Brands[H]->SetAbsolute(true, true, true);
		// (on the people's channel too, so the lens-riding fill and key light its iron guard and rawhide grip as
		// they light Arin: against the snow sky they read as a black silhouette)
		// (not the people's channel: its rim rides Arin's play camera and lit the brand from the front in every
		// other view; the brand's own key on channel 2 follows the view instead, TickBrandKey)
		if (LGUE3::R11On()) Brands[H]->LightingChannels.bChannel2 = true;
		else if (LGUE3::R10On()) Brands[H]->LightingChannels.bChannel1 = true;
		Brands[H]->RegisterComponent();

		if (CuffMesh)
		{
			Cuffs[H] = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherCuff%d"), H));
			Cuffs[H]->SetStaticMesh(CuffMesh);
			CuffMids[H] = Cuffs[H]->GetNumMaterials() > 0 ? Cuffs[H]->CreateDynamicMaterialInstance(0) : nullptr;
			Cuffs[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Cuffs[H]->bAffectDistanceFieldLighting = false;
			Cuffs[H]->SetAbsolute(true, true, true);
			if (LGUE3::R11On()) Cuffs[H]->LightingChannels.bChannel2 = true;
			Cuffs[H]->RegisterComponent();
		}

		// v12: a warm light on each thrown brand (no shadows, off in the hand)
		Lights[H] = NewObject<UPointLightComponent>(Owner, *FString::Printf(TEXT("TetherLight%d"), H));
		Lights[H]->SetIntensityUnits(ELightUnits::Candelas);
		Lights[H]->SetIntensity(LightCandelas);
		Lights[H]->SetLightColor(FLinearColor(1.f, 0.45f, 0.15f));
		Lights[H]->SetAttenuationRadius(400.f);
		Lights[H]->SetCastShadows(false);
		// (on the people's channel only: lit by its own light 40 cm away, the near-black brand read as copper)
		if (LGUE3::R6On()) { Lights[H]->LightingChannels.bChannel0 = false; Lights[H]->LightingChannels.bChannel1 = true; }
		Lights[H]->SetAbsolute(true, true, true);
		Lights[H]->RegisterComponent();
		Lights[H]->SetVisibility(false);

		Trails[H] = NewObject<UProceduralMeshComponent>(Owner, *FString::Printf(TEXT("TetherTrail%d"), H));
		Trails[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Trails[H]->SetCastShadow(false);
		Trails[H]->SetAbsolute(true, true, true);
		Trails[H]->RegisterComponent();
		Trails[H]->SetWorldTransform(FTransform::Identity);

		// (no flame system on the brands at all: its flipbook flames read as fireballs wrapped round the fists and
		// brands, carried and thrown; a thrown brand sheds small sparks instead, ULGTetherComponent::TickComponent)
		if (EmberTrailSystem && !LGUE3::R6On())
		{
			Embers[H] = UNiagaraFunctionLibrary::SpawnSystemAttached(EmberTrailSystem, Brands[H], NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
			if (Embers[H]) Embers[H]->Deactivate();
		}
	}
	if (LGUE3::R11On())
		if ((BrandKey = NewObject<UDirectionalLightComponent>(Owner, TEXT("TetherBrandKey"))) != nullptr)
		{
			BrandKey->SetAbsolute(true, true, true);
			BrandKey->SetIntensity(CVarR11BrandKey.GetValueOnGameThread());
			BrandKey->SetLightColor(FLinearColor(1.f, 0.93f, 0.85f));
			BrandKey->SetCastShadows(false);
			BrandKey->bAtmosphereSunLight = false;
			BrandKey->ForwardShadingPriority = -100;
			BrandKey->LightingChannels.bChannel0 = false;
			BrandKey->LightingChannels.bChannel1 = false;
			BrandKey->LightingChannels.bChannel2 = true;
			BrandKey->RegisterComponent();
			if ((BrandFill = NewObject<UDirectionalLightComponent>(Owner, TEXT("TetherBrandFill"))) != nullptr)
			{
				BrandFill->SetAbsolute(true, true, true);
				BrandFill->SetIntensity(0.f);
				BrandFill->SetCastShadows(false);
				BrandFill->bAtmosphereSunLight = false;
				BrandFill->ForwardShadingPriority = -100;
				BrandFill->LightingChannels.bChannel0 = false;
				BrandFill->LightingChannels.bChannel1 = false;
				BrandFill->LightingChannels.bChannel2 = true;
				BrandFill->RegisterComponent();
			}
			if ((BrandRim = NewObject<UDirectionalLightComponent>(Owner, TEXT("TetherBrandRim"))) != nullptr)
			{
				BrandRim->SetAbsolute(true, true, true);
				BrandRim->SetIntensity(0.f);
				BrandRim->SetCastShadows(false);
				BrandRim->bAtmosphereSunLight = false;
				BrandRim->ForwardShadingPriority = -100;
				BrandRim->LightingChannels.bChannel0 = false;
				BrandRim->LightingChannels.bChannel1 = false;
				BrandRim->LightingChannels.bChannel2 = true;
				BrandRim->RegisterComponent();
			}
		}
	// dark leather gloves over the hands (the close-up on a fist showed bare pink fingers): one rounded piece per
	// finger bone, the thumb's three, the palm and the wrist, moved onto the posed bones each frame
	if (LGUE3::R6On())
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Leather = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/V02/Arin/MI_Arin_Leather.MI_Arin_Leather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInstanceDynamic* Glove = Leather ? UMaterialInstanceDynamic::Create(Leather, this) : nullptr;
		if (Glove)
		{
			Glove->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.06f, 0.05f, 0.043f));
			Glove->SetScalarParameterValue(TEXT("RoughnessScale"), 0.85f);
		}
		for (int32 K = 0; Sphere && K < 2 * GlovePieces; ++K)
		{
			UStaticMeshComponent* G = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("Glove%d"), K));
			G->SetStaticMesh(Sphere);
			if (Glove) G->SetMaterial(0, Glove);
			G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			G->SetCastShadow(false);
			G->bAffectDistanceFieldLighting = false;
			G->SetAbsolute(true, true, true);
			G->LightingChannels = Body() ? Body()->LightingChannels : G->LightingChannels;
			G->RegisterComponent();
			GloveParts.Add(G);
		}
	}
	// (blade spec v2): the hero's height, the glove's one leather, the grip's rawhide, the sparks' own drawing,
	// the hit light and the capture's edge clones
	if (LGUE3::R8On())
	{
		if (const USkeletalMeshComponent* Mesh = Body(); Mesh && Mesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& Ref = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
			const int32 HeadI = Ref.FindBoneIndex(TEXT("head"));
			if (HeadI != INDEX_NONE) HeroH = (static_cast<float>(FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, HeadI).GetLocation().Z) + 14.f) * static_cast<float>(Mesh->GetComponentScale().Z);
		}
		if (BrandMesh)
		{
			const FBox B = BrandMesh->GetBoundingBox();
			const float Reach = static_cast<float>(FMath::Max(FVector::DotProduct(B.Max, BrandLong), FVector::DotProduct(B.Min, BrandLong)));
			TipLocal = BrandLong * Reach;
		}
		ClipMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_LGClip.M_LGClip"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		MaskSolid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BrandIron.M_BrandIron"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		// (the same sparks for every round: round 8's own M_FX_HardSpark compiled on no phone, drew as the engine's default material, and is gone:)
		SparkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/Materials/M_FX_HardSparkR9.M_FX_HardSparkR9"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		SparkMid = SparkMaterial ? UMaterialInstanceDynamic::Create(SparkMaterial, this) : nullptr;
		SparkMesh = NewObject<UProceduralMeshComponent>(Owner, TEXT("TetherSparks"));
		SparkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SparkMesh->SetCastShadow(false);
		SparkMesh->SetAbsolute(true, true, true);
		SparkMesh->RegisterComponent();
		SparkMesh->SetWorldTransform(FTransform::Identity);
		if (UMaterialInterface* Leather = MaskSolid)
		{
			GloveMid = UMaterialInstanceDynamic::Create(Leather, this);
			GloveMid->SetVectorParameterValue(TEXT("Color"), Lin(0x33, 0x26, 0x1D));
			GloveMid->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			GloveMid->SetScalarParameterValue(TEXT("Roughness"), 0.62f);
			GloveMid->SetScalarParameterValue(TEXT("Specular"), 0.3f);
			GloveMid->SetVectorParameterValue(TEXT("Ember"), FLinearColor::Black);
			for (UStaticMeshComponent* G : GloveParts) if (G) G->SetMaterial(0, GloveMid);
			if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), nullptr, LOAD_NoWarn | LOAD_Quiet))
				for (int32 H = 0; H < 2; ++H)
				{
					Wraps[H] = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherWrap%d"), H));
					// (V2: the wound coil, wrap and links in one mesh with its own two materials, in the cylinder's place)
					Wraps[H]->SetStaticMesh(CoilMesh ? CoilMesh.Get() : Cyl);
					if (!CoilMesh) Wraps[H]->SetMaterial(0, GloveMid);
					// (the coil's own leather is a round tube, his forearm is thicker at the back: the tube came through the
					// skin in dark torn teeth over the bracer his body wears. The chain now lies on that bracer, the tube is not drawn)
					else if (const int32 Tube = Wraps[H]->GetMaterialIndex(TEXT("Leather")); ClipMaterial && Tube != INDEX_NONE) Wraps[H]->SetMaterial(Tube, ClipMaterial);
					Wraps[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Wraps[H]->SetCastShadow(false);
					Wraps[H]->SetAbsolute(true, true, true);
					Wraps[H]->LightingChannels = Body() ? Body()->LightingChannels : Wraps[H]->LightingChannels;
					Wraps[H]->RegisterComponent();
					// (hidden until PlaceGloves puts it on the forearm; registered, it stood at the world origin)
					if (LGUE3::R11On()) Wraps[H]->SetVisibility(false);
				}
		}
		for (int32 H = 0; H < 2; ++H)
		{
			if (bCinderBrand && Brands[H])
			{
				GripMids[H] = Brands[H]->CreateDynamicMaterialInstance(3);
				EdgeClones[H] = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherEdgeMask%d"), H));
				EdgeClones[H]->SetStaticMesh(BrandMesh);
				EdgeClones[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				EdgeClones[H]->SetCastShadow(false);
				EdgeClones[H]->SetAbsolute(true, true, true);
				EdgeClones[H]->RegisterComponent();
				if (ClipMaterial) { EdgeClones[H]->SetMaterial(0, ClipMaterial); EdgeClones[H]->SetMaterial(3, ClipMaterial); }
				if (EdgeMids[H]) EdgeClones[H]->SetMaterial(1, EdgeMids[H]);
				if (VentMids[H]) EdgeClones[H]->SetMaterial(2, VentMids[H]);
				EdgeClones[H]->SetRenderCustomDepth(true);
				EdgeClones[H]->SetCustomDepthStencilValue(2);
				EdgeClones[H]->SetVisibility(false);
			}
		}
		// (one point light per hit, #FF7A1E, 2 m, 0.08 s, no shadows: two in turn)
		for (int32 K = 0; K < 3; ++K)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(Owner, *FString::Printf(TEXT("TetherHitLight%d"), K));
			L->SetIntensityUnits(ELightUnits::Candelas);
			// (8 cd over 0.9 m: at 25 cd and 2 m it laid a 2-3 m orange pool on the snow and washed the foe orange)
			L->SetIntensity(LGUE3::R9On() ? 8.f : 25.f);
			L->SetLightColor(Lin(0xFF, 0x7A, 0x1E));
			L->SetAttenuationRadius(LGUE3::R9On() ? 90.f : 200.f);
			L->SetCastShadows(false);
			L->SetAbsolute(true, true, true);
			L->RegisterComponent();
			L->SetVisibility(false);
			HitLights.Add(L);
			HitLightLeft.Add(0.f);
		}
		for (int32 H = 0; H < 2; ++H) if (Embers[H]) Embers[H]->Deactivate();
		// spec v2 6.4: bloom Standard at 0.6 over a threshold of 1 (a halo round the hot edge and the vent only), and no lens
		// flare anywhere (it drew the starbursts); one unbound volume over the levels' own
		if (Cast<APawn>(Owner) && Cast<APawn>(Owner)->IsPlayerControlled())
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			if (APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>(SP))
			{
				V->bUnbound = true;
				V->Priority = 10000.f;
				V->BlendWeight = 1.f;
				FPostProcessSettings& PS = V->Settings;
				PS.bOverride_BloomMethod = true;
				PS.BloomMethod = BM_SOG;
				PS.bOverride_BloomIntensity = true;
				PS.BloomIntensity = 0.6f;
				PS.bOverride_BloomThreshold = true;
				PS.BloomThreshold = 1.f;
				PS.bOverride_LensFlareIntensity = true;
				PS.LensFlareIntensity = 0.f;
			}
		}
	}
	// (spec v2 5.1, 12.1): an authored closed fist in place of the composed pieces (round 10's 15 overlapping
	// ellipsoids read as a smooth mitten with bead fingertips, and as an open claw with a brand out)
	if (LGUE3::R11On())
		if (UStaticMesh* FistMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Tethers/SM_GloveFistR11.SM_GloveFistR11"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			for (int32 H = 0; H < 2; ++H)
			{
				Fists[H] = NewObject<UStaticMeshComponent>(Owner, *FString::Printf(TEXT("TetherFist%d"), H));
				Fists[H]->SetStaticMesh(FistMesh);
				if (GloveMid) Fists[H]->SetMaterial(0, GloveMid);
				Fists[H]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Fists[H]->SetCastShadow(false);
				Fists[H]->bAffectDistanceFieldLighting = false;
				Fists[H]->SetAbsolute(true, true, true);
				Fists[H]->LightingChannels = Body() ? Body()->LightingChannels : Fists[H]->LightingChannels;
				Fists[H]->RegisterComponent();
				Fists[H]->SetVisibility(false);
			}
	// the blades, chain, sparks and their trims light nothing through the global illumination (Lumen picked up
	// round 8's brighter brand body, edge bands and hot links and washed Arin's arms, shoulders and face red-orange in
	// the Cinderwood, the only level that runs it in play); the scene's own lights still light them
	if (LGUE3::R9On())
	{
		TArray<UPrimitiveComponent*> Parts;
		for (int32 H = 0; H < 2; ++H)
			for (UPrimitiveComponent* P : { static_cast<UPrimitiveComponent*>(Links[H].Get()), static_cast<UPrimitiveComponent*>(Brands[H].Get()), static_cast<UPrimitiveComponent*>(Cuffs[H].Get()), static_cast<UPrimitiveComponent*>(Trails[H].Get()), static_cast<UPrimitiveComponent*>(EdgeClones[H].Get()), static_cast<UPrimitiveComponent*>(Wraps[H].Get()) })
				if (P) Parts.Add(P);
		if (SparkMesh) Parts.Add(SparkMesh);
		for (UStaticMeshComponent* G : GloveParts) if (G) Parts.Add(G);
		for (int32 H = 0; H < 2; ++H) if (Fists[H]) Parts.Add(Fists[H]);
		for (UPrimitiveComponent* P : Parts)
		{
			P->bAffectDynamicIndirectLighting = false;
			P->bAffectDistanceFieldLighting = false;
			P->MarkRenderStateDirty();
		}
	}
	SetTethersVisible(bVisible);
}

bool ULGTetherComponent::HeroFrame(FVector& Origin, FVector& Fwd, FVector& Right) const
{
	const ACharacter* C = Cast<ACharacter>(GetOwner());
	if (!C) return false;
	Fwd = C->GetActorForwardVector();
	Right = C->GetActorRightVector();
	FVector P = C->GetActorLocation();
	if (const USkeletalMeshComponent* M = C->GetMesh(); M && M->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE) P = M->GetBoneLocation(TEXT("pelvis"));
	const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	Origin = FVector(P.X, P.Y, C->GetActorLocation().Z - Half);
	return true;
}

void ULGTetherComponent::ChainPoints(int32 Hand, TArray<FVector>& Out) const
{
	Out.Reset();
	if (Hand < 0 || Hand > 1) return;
	if (Drawn[Hand].Num()) Out = Drawn[Hand];
	else Out = Chains[Hand].Pos;
}

FTransform ULGTetherComponent::BrandTransform(int32 Hand) const
{
	return Hand >= 0 && Hand < 2 && Brands[Hand] ? Brands[Hand]->GetComponentTransform() : FTransform::Identity;
}

FVector ULGTetherComponent::BrandTip(int32 Hand) const
{
	return Hand >= 0 && Hand < 2 && Brands[Hand] ? Brands[Hand]->GetComponentTransform().TransformPosition(TipLocal.IsZero() ? BrandLong * 64.f : TipLocal) : FVector::ZeroVector;
}

int32 ULGTetherComponent::LiveStreakSparks() const
{
	int32 N = 0;
	for (const FSpark& S : Sparks) N += S.bStreak;
	return N;
}

void ULGTetherComponent::SetMaskMode(bool bOn)
{
	bMask = bOn;
	for (int32 H = 0; H < 2; ++H)
	{
		if (UStaticMeshComponent* B = Brands[H])
		{
			B->SetRenderCustomDepth(bOn);
			B->SetCustomDepthStencilValue(1);
			if (bOn && ClipMaterial && bCinderBrand)
			{
				SavedBrandMats[H] = { B->GetMaterial(1), B->GetMaterial(2) };
				B->SetMaterial(1, ClipMaterial);
				B->SetMaterial(2, ClipMaterial);
			}
			else if (!bOn && SavedBrandMats[H].Num() == 2)
			{
				B->SetMaterial(1, SavedBrandMats[H][0]);
				B->SetMaterial(2, SavedBrandMats[H][1]);
				SavedBrandMats[H].Reset();
			}
		}
		if (UStaticMeshComponent* E = EdgeClones[H])
		{
			E->SetVisibility(bOn && bVisible);
			if (Brands[H]) E->SetWorldTransform(Brands[H]->GetComponentTransform());
		}
		if (Links[H]) { Links[H]->SetRenderCustomDepth(bOn); Links[H]->SetCustomDepthStencilValue(3); }
	}
	for (UStaticMeshComponent* G : GloveParts) if (G) { G->SetRenderCustomDepth(bOn); G->SetCustomDepthStencilValue(4); }
	for (int32 H = 0; H < 2; ++H) if (Fists[H]) { Fists[H]->SetRenderCustomDepth(bOn); Fists[H]->SetCustomDepthStencilValue(4); }
	if (SparkMesh)
	{
		SparkMesh->SetRenderCustomDepth(bOn);
		SparkMesh->SetCustomDepthStencilValue(5);
		DrawSparks();
	}
}

FVector ULGTetherComponent::HandBone(const USkeletalMeshComponent* Mesh, const FName& Name) const
{
	// (a hand bone as posed before its skin was folded away; any other bone as it is)
	if (const ULGAnimInstance* A = Mesh ? Cast<ULGAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		FVector P;
		if (A->HandBoneLocation(Name, P)) return P;
	}
	return Mesh ? Mesh->GetBoneLocation(Name) : FVector::ZeroVector;
}

void ULGTetherComponent::PlaceGloves()
{
	USkeletalMeshComponent* Mesh = Body();
	if (!Mesh || GloveParts.Num() != 2 * GlovePieces) return;
	// a glove the size of a hand (round 6's pieces were 1.45x the mesh's scale: fingers like capsules, the left
	// fist a dome twice a hand's size); the palm closed at its sides and the thumb's root, where the skin still showed
	const bool bR7 = LGUE3::R7On();
	const float S = static_cast<float>(Mesh->GetComponentScale().X) * (bR7 ? 1.08f : 1.45f);
	const bool bShow = Mesh->IsVisible() && !GetOwner()->IsHidden();
	// (spec v2 5.1-5.2): the leather wrap from 4 cm past the wrist to the iron cuff 4 cm below the elbow.
	// (one placement for both ways of drawing the hand; round 11's fist branch skipped the only code
	// that placed it, so while a brand was out or carried both wraps stood at the world origin at full size: a 1 m dark
	// drum on the main path of Chapter II and Chapter III, and no wrap under the coil)
	auto PlaceWrap = [&](int32 H, const FVector& W, const FVector& E)
	{
		UStaticMeshComponent* Wr = Wraps[H];
		if (!Wr) return;
		const FVector AlongArm = (E - W).GetSafeNormal();
		const float Arm = static_cast<float>(FVector::Dist(W, E));
		// (the wound coil ends where his forearm is thickest, 8.5 cm below the elbow. 4 cm below it the wrap stood 2 mm
		// out of his skin down to 7 cm and lay under it from 8 to 10: a dark torn patch on the front of both forearms in every
		// close shot of him. Measured on SKM_Arin at the game's scale, his elbow bent by 5 to 120 degrees)
		const float Below = LGUE3::R11On() && CoilMesh ? 8.5f : CoilBelowElbow;
		const FVector A0 = W + AlongArm * 4.f, A1 = W + AlongArm * FMath::Max(8.f, Arm - Below);
		Wr->SetVisibility(bShow && !Forge.bWoundAway);
		// (on the forearm, 5 cm out, not 6.1)
		const float WrapD = LGUE3::R11On() ? 2.f * CVarR11CoilWrap.GetValueOnGameThread() / 100.f : 0.122f;
		if (CoilMesh)
		{
			// the wound coil: authored along +X with its wrist end at -X, the wrap 19.25 cm long and 5 cm in radius about
			// its origin. Laid along the forearm between the same two points, turned with the forearm's own bone so it
			// does not swim round the arm, as long as the gap and as thick as the wrap was
			const FVector Twist = Mesh->GetBoneIndex(LowerArmBones[H]) != INDEX_NONE ? Mesh->GetBoneQuaternion(LowerArmBones[H]).GetAxisZ() : FVector::UpVector;
			Wr->SetWorldLocationAndRotation((A0 + A1) * 0.5f, FRotationMatrix::MakeFromXZ(AlongArm, Twist).ToQuat());
			Wr->SetWorldScale3D(FVector(static_cast<float>(FVector::Dist(A0, A1)) / 19.25f, WrapD / 0.10f, WrapD / 0.10f));
			return;
		}
		Wr->SetWorldLocationAndRotation((A0 + A1) * 0.5f, FRotationMatrix::MakeFromZ(AlongArm).ToQuat());
		Wr->SetWorldScale3D(FVector(WrapD, WrapD, static_cast<float>(FVector::Dist(A0, A1)) / 100.f));
	};
	for (int32 H = 0; H < 2; ++H)
	{
		const TCHAR* Sd = H == 0 ? TEXT("r") : TEXT("l");
		auto B = [&](const TCHAR* Name) { return FName(*FString::Printf(TEXT("%s_%s"), Name, Sd)); };
		auto Has = [&](const FName& N) { return Mesh->GetBoneIndex(N) != INDEX_NONE; };
		int32 K = H * GlovePieces;
		auto Hide = [&]() { if (UStaticMeshComponent* G = GloveParts[K++]) G->SetVisibility(false); };
		auto Put = [&](const FVector& A, const FVector& Bp, float R)
		{
			UStaticMeshComponent* G = GloveParts[K++];
			if (!G) return;
			const FVector D = Bp - A;
			const float Len = static_cast<float>(D.Size());
			G->SetVisibility(bShow && Len > 0.1f);
			if (Len <= 0.1f) return;
			G->SetWorldLocationAndRotation((A + Bp) * 0.5f, FRotationMatrix::MakeFromX(D / Len).ToQuat());
			G->SetWorldScale3D(FVector((Len + 2.f * R) / 100.f, 2.f * R / 100.f, 2.f * R / 100.f));
		};
		const FName Hand = B(TEXT("hand"));
		if (!Has(Hand)) { for (int32 I = 0; I < GlovePieces; ++I) if (GloveParts[K + I]) GloveParts[K + I]->SetVisibility(false); continue; }
		// the authored fist while the tethers are out or carried (the composed pieces stay for an empty hand)
		if (Fists[H])
		{
			const bool bFistNow = LGUE3::R11On() && (bVisible || bSceneFist[H]) && Has(B(TEXT("index_01"))) && Has(B(TEXT("pinky_01"))) && Has(B(TEXT("thumb_01")));
			if (bFistNow)
			{
				for (int32 I = 0; I < GlovePieces; ++I) if (GloveParts[K + I]) GloveParts[K + I]->SetVisibility(false);
				Fists[H]->SetVisibility(bShow);
				// (the wrap under the coil, on the forearm; none at all if the forearm is not found)
				FVector W, E;
				if (Forearm(H, W, E)) PlaceWrap(H, W, E);
				else if (Wraps[H]) Wraps[H]->SetVisibility(false);
				continue;
			}
			Fists[H]->SetVisibility(false);
		}
		const FVector Wrist = HandBone(Mesh, Hand);
		// the fingers and the thumb: three pieces each, the last on to a tip as long as the middle bone
		struct FF { const TCHAR* Name; float R; };
		const float K7 = bR7 ? 0.98f : 1.f;
		// (spec v2 5.1, 12.1): a closed fist drawn from the hand's own frame, carried and with its brand out: each
		// finger curled from its knuckle toward the palm (75, 165, 235 degrees), the thumb across the index and middle
		// fingers. The posed finger bones curled the wrong way or not at all in Brand Lance, Tether Pull and the Cyclone
		// (open hands, fingers spread, with the brand out)
		if (LGUE3::R10On() && bVisible && Has(B(TEXT("index_01"))) && Has(B(TEXT("pinky_01"))) && Has(B(TEXT("thumb_01"))))
		{
			const FVector Pi = HandBone(Mesh, B(TEXT("index_01"))), Pp = HandBone(Mesh, B(TEXT("pinky_01"))), Kn = (Pi + Pp) * 0.5f;
			FVector Palm = FVector::CrossProduct(Kn - Wrist, Pp - Pi).GetSafeNormal();
			// (the palm's side is the thumb's: the thumb's root stands in front of the knuckles' plane)
			if (FVector::DotProduct(Palm, HandBone(Mesh, B(TEXT("thumb_01"))) - (Wrist + Kn) * 0.5f) < 0.f) Palm = -Palm;
			FVector Seg2[4];
			int32 Fi = 0;
			for (const FF& F : { FF{ TEXT("index"), 1.15f * K7 }, FF{ TEXT("middle"), 1.2f * K7 }, FF{ TEXT("ring"), 1.1f * K7 }, FF{ TEXT("pinky"), 0.95f * K7 } })
			{
				const FName B1 = B(*FString::Printf(TEXT("%s_01"), F.Name)), B2 = B(*FString::Printf(TEXT("%s_02"), F.Name)), B3 = B(*FString::Printf(TEXT("%s_03"), F.Name));
				if (!Has(B1) || !Has(B2) || !Has(B3)) { K += 3; ++Fi; continue; }
				const FVector P1 = HandBone(Mesh, B1);
				const float L1 = static_cast<float>(FVector::Dist(P1, HandBone(Mesh, B2))), L2 = static_cast<float>(FVector::Dist(HandBone(Mesh, B2), HandBone(Mesh, B3))), L3 = L2 * 0.75f;
				FVector D = (P1 - Wrist);
				D = (D - Palm * FVector::DotProduct(D, Palm)).GetSafeNormal();
				auto Bent = [&](float Deg) { const float A = FMath::DegreesToRadians(Deg); return D * FMath::Cos(A) + Palm * FMath::Sin(A); };
				const FVector Q1 = P1 + Bent(75.f) * L1, Q2 = Q1 + Bent(165.f) * L2, Q3 = Q2 + Bent(235.f) * L3;
				Put(P1, Q1, F.R * S);
				Put(Q1, Q2, F.R * S * 0.95f);
				Put(Q2, Q3, F.R * S * 0.9f);
				if (Fi < 4) Seg2[Fi] = (Q1 + Q2) * 0.5f;
				++Fi;
			}
			const FVector T1 = HandBone(Mesh, B(TEXT("thumb_01")));
			const FVector Over = (Seg2[0] + Seg2[1]) * 0.5f + Palm * (1.4f * S);
			const FVector Tm = FMath::Lerp(T1, Over, 0.5f) + Palm * (1.2f * S);
			const FVector Tt = Over + (Over - T1).GetSafeNormal() * (1.5f * S);
			Put(T1, Tm, 1.35f * K7 * S);
			Put(Tm, Over, 1.35f * K7 * S * 0.95f);
			Put(Over, Tt, 1.35f * K7 * S * 0.9f);
		}
		else
		for (const FF& F : { FF{ TEXT("index"), 1.15f * K7 }, FF{ TEXT("middle"), 1.2f * K7 }, FF{ TEXT("ring"), 1.1f * K7 }, FF{ TEXT("pinky"), 0.95f * K7 }, FF{ TEXT("thumb"), 1.35f * K7 } })
		{
			const FName B1 = B(*FString::Printf(TEXT("%s_01"), F.Name)), B2 = B(*FString::Printf(TEXT("%s_02"), F.Name)), B3 = B(*FString::Printf(TEXT("%s_03"), F.Name));
			if (!Has(B1) || !Has(B2) || !Has(B3)) { K += 3; continue; }
			const FVector P1 = HandBone(Mesh, B1), P2 = HandBone(Mesh, B2), P3 = HandBone(Mesh, B3);
			const FVector Tip = P3 + (P3 - P2) * (bR7 ? 0.75f : 0.85f);
			Put(P1, P2, F.R * S);
			Put(P2, P3, F.R * S * 0.95f);
			Put(P3, Tip, F.R * S * 0.9f);
		}
		// the palm: wrist to knuckles, index side to little finger's
		const FName I1 = B(TEXT("index_01")), P1n = B(TEXT("pinky_01")), T1 = B(TEXT("thumb_01")), T2 = B(TEXT("thumb_02"));
		const bool bPalm = Has(I1) && Has(P1n);
		{
			UStaticMeshComponent* G = GloveParts[K++];
			if (G && bPalm)
			{
				const FVector Pi = HandBone(Mesh, I1), Pp = HandBone(Mesh, P1n), Kn = (Pi + Pp) * 0.5f;
				const FVector X = (Kn - Wrist).GetSafeNormal();
				const FMatrix M = FRotationMatrix::MakeFromXY(X, Pi - Pp);
				G->SetVisibility(bShow);
				G->SetWorldLocationAndRotation(FMath::Lerp(Wrist, Kn, 0.55f), M.ToQuat());
				if (bR7) G->SetWorldScale3D(FVector((FVector::Dist(Kn, Wrist) + 2.6f * S) / 100.f, (FVector::Dist(Pi, Pp) + 2.2f * S) / 100.f, 3.3f * S / 100.f));
				else G->SetWorldScale3D(FVector((FVector::Dist(Kn, Wrist) + 3.6f * S) / 100.f, (FVector::Dist(Pi, Pp) + 3.6f * S) / 100.f, 4.0f * S / 100.f));
			}
			else if (G) G->SetVisibility(false);
		}
		// the cuff of the glove over the wrist (inside the chain's coil, a forearm's width)
		{
			FVector W, E;
			if (Forearm(H, W, E))
			{
				const FVector AlongArm = (E - W).GetSafeNormal();
				if (LGUE3::R8On())
				{
					// (spec v2 5.1-5.2: the gauntlet cuff 6 cm past the wrist, 4.5 cm out at its open end; the leather wrap
					// from it to the iron cuff 4 cm below the elbow)
					Put(W + AlongArm * 6.f, W - AlongArm * 1.f, 4.3f);
					PlaceWrap(H, W, E);
				}
				else if (bR7) Put(W + (E - W).GetSafeNormal() * 5.f, W + (W - E).GetSafeNormal() * 1.f, 2.9f * S);
				else Put(W + (E - W).GetSafeNormal() * 7.f, W + (W - E).GetSafeNormal() * 1.5f, 3.9f * S);
			}
			else
			{
				++K;
				if (LGUE3::R11On() && Wraps[H]) Wraps[H]->SetVisibility(false);
			}
		}
		// the palm's two edges (wrist to the index knuckle, wrist to the little finger's) and the thumb's root
		// (the wrist to the thumb's second joint): the closed fist's skin showed there as a pink wedge
		if (bR7 && bPalm)
		{
			const FVector Pi = HandBone(Mesh, I1), Pp = HandBone(Mesh, P1n);
			Put(FMath::Lerp(Wrist, Pi, 0.12f), Pi, 1.55f * S);
			Put(FMath::Lerp(Wrist, Pp, 0.12f), Pp, 1.4f * S);
			if (Has(T1) && Has(T2)) Put(FMath::Lerp(Wrist, HandBone(Mesh, T1), 0.3f), HandBone(Mesh, T2), 1.7f * S);
			else Hide();
		}
		else { Hide(); Hide(); Hide(); }
	}
}

bool ULGTetherComponent::BladeEmberNow() const
{
	const ALGCharacter* A = Cast<ALGCharacter>(GetOwner());
	const ULGComboComponent* Cb = A ? A->GetCombo() : nullptr;
	const LGCore::MoveSpec* M = Cb ? Cb->GetCurrentMove() : nullptr;
	return M && LGCore::Mark::EmberMove(M->Name, M->Unlock);
}

namespace
{
	// (what the metal the blade came with says, whatever a scene has set on it since)
	float GlowOf(const UMaterialInstanceDynamic* M, const TCHAR* Which)
	{
		float V = 0.f;
		if (M && M->Parent) M->Parent->GetScalarParameterValue(FMaterialParameterInfo(Which), V);
		return V;
	}
}

void ULGTetherComponent::ApplyBladeGlow(int32 Hand)
{
	// (the rebuilt brand's MI_TetherV2_Edge / _Vent take "Glow" x (GlowRest + Heat x GlowHeat); none of the names the
	// older brand is painted by below, so a blade skin is applied here too)
	if (!bBrandV2) return;
	FLinearColor Tint;
	const bool bTint = LGShopRuntime::BladeTint(Tint);
	// (the edge is honed steel at rest, as painted: its magenta heat comes up only as a pulse while the brand is swung or
	// thrown (its heat over the carried 0.35, full at 1) and through an ember move)
	const float EdgePulse = FMath::Max(FMath::Clamp((Chains[Hand].H - 0.4f) / 0.6f, 0.f, 1.f), BladeEmberNow() ? 1.f : 0.f);
	if (EdgeMids[Hand]) EdgeMids[Hand]->SetVectorParameterValue(TEXT("Glow"), (bSkin ? Rgb(Skin.Edge) : BladeEdgeGlow) * EdgePulse);
	if (VentMids[Hand]) VentMids[Hand]->SetVectorParameterValue(TEXT("Glow"), bSkin ? Rgb(Skin.Vent) * LGCore::BladeSkin::FlickerAt(GetWorld()->GetTimeSeconds(), Skin.Flicker) : BladeVentGlow);
	// (while the forge's lamp burns at his fist it keeps the fire's own colour, SetForge; from its end on the blade's)
	if (Lights[Hand] && Forge.Lamp[Hand] <= 0.f) Lights[Hand]->SetLightColor(bTint ? Tint : BladeMagenta);
	if (!Forge.bGlows) return;
	// (LGCore/LGForge.h: just made, they are red-hot through and through, all four metals of them; the glow that is their own
	// comes as that one goes)
	const LGCore::Forge::FShine S = LGCore::Forge::Shine(Forge.Red);
	const FLinearColor Fire(static_cast<float>(S.R), static_cast<float>(S.G), static_cast<float>(S.B));
	const auto Say = [&Fire, H = Chains[Hand].H](UMaterialInstanceDynamic* M, const FLinearColor& Own)
	{
		if (!M) return;
		M->SetVectorParameterValue(TEXT("Glow"), Fire + Own * (GlowOf(M, TEXT("GlowRest")) + H * GlowOf(M, TEXT("GlowHeat"))));
		M->SetScalarParameterValue(TEXT("GlowRest"), 1.f);
		M->SetScalarParameterValue(TEXT("GlowHeat"), 0.f);
	};
	Say(IronMids[Hand], FLinearColor::Black);
	if (IronMids[Hand]) IronMids[Hand]->SetScalarParameterValue(TEXT("UseMask"), 0.f); // (a bought blade's mask lets the light through at its splashes only: red-hot is the whole steel. ApplySkin sets it again)
	Say(EdgeMids[Hand], (bSkin ? Rgb(Skin.Edge) : BladeEdgeGlow) * (EdgePulse * Forge.Own));
	Say(VentMids[Hand], (bSkin ? Rgb(Skin.Vent) : BladeVentGlow) * Forge.Own);
	Say(GripMids[Hand], FLinearColor::Black);
}

FLinearColor ULGTetherComponent::SkinHue() const
{
	const FLinearColor E = Rgb(Skin.Edge);
	return E / FMath::Max(1e-3f, E.GetMax());
}

void ULGTetherComponent::ApplySkin(int32 Hand)
{
	if (!bBrandV2 || (!bSkin && !bSkinSet[Hand])) return;
	// what the painted steel, edge, vent and grip take over from the skin, and give back when it is taken off
	auto Give = [this](UMaterialInstanceDynamic* M, const TCHAR* Name, float V)
	{
		if (!M) return;
		if (!bSkin && M->Parent) M->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), V);
		M->SetScalarParameterValue(Name, V);
	};
	auto GiveV = [this](UMaterialInstanceDynamic* M, const TCHAR* Name, FLinearColor V)
	{
		if (!M) return;
		if (!bSkin && M->Parent) M->Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(Name), V);
		M->SetVectorParameterValue(Name, V);
	};
	const float Now = bSkin ? LGCore::BladeSkin::FlickerAt(GetWorld()->GetTimeSeconds(), Skin.Flicker) : 1.f;
	UMaterialInstanceDynamic *Iron = IronMids[Hand], *Edge = EdgeMids[Hand], *Vent = VentMids[Hand], *Grip = GripMids[Hand];
	// (the painted magenta round the vent in the skin's colour, where the paint's material knows it: SkinMix is 0 for his own blade)
	const float Paint = FMath::Max(0.05f, Skin.BodyPaint);
	for (UMaterialInstanceDynamic* M : { Iron, Edge, Vent, Grip })
	{
		Give(M, TEXT("SkinMix"), bSkin ? 1.f : 0.f);
		GiveV(M, TEXT("SkinColor"), bSkin ? Rgb(Skin.Rim) / Paint : FLinearColor::Black);
	}
	Give(Iron, TEXT("PaintGain"), Skin.BodyPaint);
	Give(Iron, TEXT("GlowRest"), 1.f);
	Give(Iron, TEXT("UseMask"), Skin.BodyMask);
	GiveV(Iron, TEXT("Glow"), Rgb(Skin.Body) * Now);
	Give(Edge, TEXT("PaintGain"), FMath::Min(1.f, Skin.BodyPaint * 1.3f));
	Give(Vent, TEXT("PaintGain"), 0.f);  // (its paint is all magenta: only the light is left)
	Give(Vent, TEXT("GlowHeat"), 0.35f); // (thrown it burns a third brighter, not twice: twice is white)
	if (UStaticMeshComponent* W = Wraps[Hand]; W && CoilMesh)
	{
		// the wound chain on his forearm: every slot but the leather tube, which is not drawn
		const int32 Tube = W->GetMaterialIndex(TEXT("Leather"));
		if (!bSkin)
		{
			for (int32 K = 0; K < W->GetNumMaterials(); ++K) if (K != Tube) W->SetMaterial(K, nullptr);
			CoilMids[Hand] = nullptr;
		}
		else
		{
			if (!CoilMids[Hand])
				for (int32 K = 0; K < W->GetNumMaterials(); ++K)
					if (K != Tube)
					{
						if (!CoilMids[Hand]) CoilMids[Hand] = W->CreateDynamicMaterialInstance(K);
						else W->SetMaterial(K, CoilMids[Hand]);
					}
			if (UMaterialInstanceDynamic* C = CoilMids[Hand])
			{
				C->SetScalarParameterValue(TEXT("PaintGain"), Skin.CoilPaint);
				C->SetScalarParameterValue(TEXT("GlowRest"), 1.f);
				C->SetVectorParameterValue(TEXT("Glow"), Rgb(Skin.Coil) * Now);
			}
		}
	}
	if (bSkin)
		if (UMaterialInstanceDynamic* M = ChainMids[Hand])
		{
			M->SetVectorParameterValue(TEXT("Color"), Rgb(Skin.LinkBase));
			M->SetVectorParameterValue(TEXT("HotColor"), Rgb(Skin.LinkHot) * Now);
			M->SetScalarParameterValue(TEXT("Metallic"), Skin.LinkMetal);
			M->SetScalarParameterValue(TEXT("Roughness"), Skin.LinkRough);
			M->SetScalarParameterValue(TEXT("HotIntensity"), 1.2f);
		}
	bSkinSet[Hand] = bSkin;
}

void ULGTetherComponent::SetForge(const FLGForgeHands& In)
{
	const FLGForgeHands Was = Forge;
	Forge = In;
	for (int32 H = 0; H < 2; ++H)
	{
		// (what the game shows without being asked in every frame; the wound chain is asked in PlaceGloves)
		if (Brands[H] && Was.bBladesAway != In.bBladesAway) Brands[H]->SetVisibility(bVisible && !In.bBladesAway);
		if (Cuffs[H] && Was.bCuffsAway != In.bCuffsAway) Cuffs[H]->SetVisibility(bVisible && !In.bCuffsAway);
		if (Was.bGlows && !In.bGlows && bBrandV2)
		{
			for (UMaterialInstanceDynamic* M : { IronMids[H].Get(), EdgeMids[H].Get(), VentMids[H].Get(), GripMids[H].Get() })
				if (M) for (const TCHAR* Which : { TEXT("GlowRest"), TEXT("GlowHeat") }) M->SetScalarParameterValue(Which, GlowOf(M, Which));
			for (UMaterialInstanceDynamic* M : { IronMids[H].Get(), GripMids[H].Get() }) if (M) M->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
			ApplyBladeGlow(H);
		}
		if (UPointLightComponent* Light = Lights[H]; Light && (In.Lamp[H] > 0.f || Was.Lamp[H] > 0.f))
		{
			const bool bOn = In.Lamp[H] > 0.f;
			if (Light->IsVisible() != bOn) Light->SetVisibility(bOn);
			Light->SetIntensity(bOn ? In.Lamp[H] : LightCandelas);
			Light->SetAttenuationRadius(bOn ? In.LampReach : 400.f);
			if (bOn) { Light->SetWorldLocation(In.LampAt[H]); Light->SetLightColor(FLinearColor(1.f, 0.42f, 0.12f)); }
		}
	}
}

bool ULGTetherComponent::FistDrawn(int32 Hand, FTransform& Out, FVector& Grip) const
{
	if (Hand < 0 || Hand > 1 || !Fists[Hand] || !Fists[Hand]->IsVisible()) return false;
	Out = Fists[Hand]->GetComponentTransform();
	Grip = Out.TransformPosition(FVector(9.8, 0.0, 2.2)); // (PlaceFists: where the mesh's own grip runs through it)
	return true;
}

bool ULGTetherComponent::WoundDrawn(int32 Hand, FTransform& Out) const
{
	FVector Wrist, Elbow;
	if (Hand < 0 || Hand > 1 || !CoilMesh || !Wraps[Hand] || !Fists[Hand] || !Fists[Hand]->IsVisible() || !Forearm(Hand, Wrist, Elbow)) return false;
	Out = Wraps[Hand]->GetComponentTransform();
	return true;
}

void ULGTetherComponent::ApplyLook(int32 Hand)
{
	bSkin = bBrandV2 && LGShopRuntime::BladeLook(Skin);
	ApplyBladeGlow(Hand);
	// the brand body near-black (#16120f; a lighter iron reads copper-brown in the warm key light), the edge band red
	// -> orange -> gold with less green and blue at the tip
	// so the carried 0.35 heat reads as colour, not white, and the vent a deep orange core (round 4's was a pale slit)
	if (LGUE3::R8On())
	{
		// (blade spec v2, 6): maroon iron #3A120C, metal 0.55, roughness 0.5, a constant faint #FF4A10 at 0.04; the
		// edge band's root / mid / tip emissives (the material multiplies by 0.6 + 1.6 u and by the heat: the targets at
		// heat 1 are (1.4, 0.10, 0.02), (2.6, 0.50, 0.03), (3.0, 1.10, 0.12)); the vent (2.8, 0.95, 0.10) at heat 1 (its
		// material multiplies by 1.6 H); the grip rawhide #6B4A2E; the cuff iron #4A4440, metal 0.85, roughness 0.45
		const float Eg = CVarR8Edge.GetValueOnGameThread(), Vg = CVarR8Vent.GetValueOnGameThread();
		const bool bR9 = LGUE3::R9On();
		if (UMaterialInstanceDynamic* I = IronMids[Hand])
		{
			if (bR9)
			{
				// maroon that shades (a dielectric-leaning iron lit by the scene, the ember a glow in the dark parts
				// only), and the fittings below the blade's root iron #4A4440 (the guard plate starts at 0.203 of the brand's
				// length from the ring, the blade at 0.262: BladeFrom between them)
				I->SetVectorParameterValue(TEXT("Color"), Lin(0x3A, 0x12, 0x0C) * CVarR9BodyLift.GetValueOnGameThread());
				I->SetScalarParameterValue(TEXT("Metallic"), 0.2f);
				I->SetScalarParameterValue(TEXT("Roughness"), 0.55f);
				I->SetScalarParameterValue(TEXT("Specular"), 0.45f);
				I->SetVectorParameterValue(TEXT("Ember"), Lin(0xFF, 0x4A, 0x10) * 0.04f * CVarR9Body.GetValueOnGameThread() + Lin(48, 20, 19) * CVarR9BodyGlow.GetValueOnGameThread());
				const float Reach = static_cast<float>(TipLocal.Size());
				I->SetVectorParameterValue(TEXT("LongAxis"), FLinearColor(BrandLong.X, BrandLong.Y, BrandLong.Z, 0.f));
				I->SetScalarParameterValue(TEXT("BladeFrom"), (Reach > 1.f ? Reach : 62.2f) * (0.165f / 0.622f));
				I->SetVectorParameterValue(TEXT("FitColor"), Lin(0x4A, 0x44, 0x40));
				I->SetScalarParameterValue(TEXT("FitMetallic"), 0.85f);
				I->SetScalarParameterValue(TEXT("FitRoughness"), 0.45f);
			}
			else
			{
			I->SetVectorParameterValue(TEXT("Color"), Lin(0x3A, 0x12, 0x0C));
			I->SetScalarParameterValue(TEXT("Metallic"), 0.55f);
			I->SetScalarParameterValue(TEXT("Roughness"), 0.5f);
			I->SetVectorParameterValue(TEXT("Ember"), Lin(0xFF, 0x4A, 0x10) * 0.04f * CVarR8Body.GetValueOnGameThread());
			}
		}
		if (UMaterialInstanceDynamic* E = EdgeMids[Hand])
		{
			E->SetVectorParameterValue(TEXT("RootColor"), FLinearColor(1.4f, 0.10f, 0.02f) / 0.66f * Eg);
			// (tuned against 6.2: the tone mapper lifts green and blue in a bright band, so the mid and tip carry less of them)
			E->SetVectorParameterValue(TEXT("MidColor"), FLinearColor(2.6f, 0.38f, 0.0f) / 1.48f * Eg);
			E->SetVectorParameterValue(TEXT("TipColor"), FLinearColor(3.0f, 0.95f, 0.02f) / 2.12f * Eg);
		}
		if (VentMids[Hand]) VentMids[Hand]->SetVectorParameterValue(TEXT("Color"), FLinearColor(2.8f, 0.95f, 0.10f) / 1.6f * Vg);
		if (GripMids[Hand]) GripMids[Hand]->SetVectorParameterValue(TEXT("Color"), Lin(0x6B, 0x4A, 0x2E));
		if (UMaterialInstanceDynamic* C = CuffMids[Hand])
		{
			C->SetVectorParameterValue(TEXT("Color"), Lin(0x4A, 0x44, 0x40));
			C->SetScalarParameterValue(TEXT("Metallic"), 0.85f);
			C->SetScalarParameterValue(TEXT("Roughness"), 0.45f);
			C->SetVectorParameterValue(TEXT("Ember"), FLinearColor::Black);
		}
		if (UMaterialInstanceDynamic* M = ChainMids[Hand])
		{
			// (spec 8: dark rust #3B2C24, metal 0.5, roughness 0.75; spec 7: the hot colour (0.62, 0.22, 0.07), the heat per link
			// exactly as written, no crawling noise)
			// (the rust lifted and less metal, the cold links read near-black (15-23, 9-12, 6-8); the hot colour
			// saturated orange, round 8's (0.62, 0.22, 0.07) x1.1 tone-mapped to a flat pale peach)
			M->SetVectorParameterValue(TEXT("Color"), Lin(0x3B, 0x2C, 0x24) * (bR9 ? CVarR9ChainLift.GetValueOnGameThread() : 1.f));
			M->SetScalarParameterValue(TEXT("Metallic"), bR9 ? 0.1f : 0.5f);
			M->SetScalarParameterValue(TEXT("Roughness"), 0.75f);
			M->SetVectorParameterValue(TEXT("HotColor"), bR9 ? FLinearColor(1.f, 0.24f, 0.025f) : FLinearColor(0.62f, 0.22f, 0.07f));
			M->SetScalarParameterValue(TEXT("HotIntensity"), bR9 ? CVarR9ChainHot.GetValueOnGameThread() : CVarR8ChainHot.GetValueOnGameThread());
			M->SetScalarParameterValue(TEXT("NoiseMix"), 0.f);
		}
		// a rust chain that stays rust in shade, fading from orange near the brand; iron fittings and a rawhide
		// grip that read as iron and leather, not black
		if (LGUE3::R10On())
		{
			if (UMaterialInstanceDynamic* M = ChainMids[Hand])
			{
				M->SetVectorParameterValue(TEXT("Color"), Lin(0x3B, 0x2C, 0x24) * CVarR10ChainLift.GetValueOnGameThread());
				M->SetScalarParameterValue(TEXT("Metallic"), 0.f);
				M->SetScalarParameterValue(TEXT("Roughness"), 0.85f);
				M->SetVectorParameterValue(TEXT("HotColor"), FLinearColor(1.f, 0.27f, 0.03f));
				M->SetScalarParameterValue(TEXT("HotIntensity"), CVarR10ChainHot.GetValueOnGameThread());
			}
			if (UMaterialInstanceDynamic* I = IronMids[Hand])
			{
				I->SetVectorParameterValue(TEXT("FitColor"), Lin(0x4A, 0x44, 0x40) * (LGUE3::R11On() ? CVarR11FitLift : CVarR10FitLift).GetValueOnGameThread());
				I->SetScalarParameterValue(TEXT("FitMetallic"), 0.35f);
				I->SetScalarParameterValue(TEXT("FitRoughness"), 0.55f);
			}
			if (GripMids[Hand]) GripMids[Hand]->SetVectorParameterValue(TEXT("Color"), Lin(0x6B, 0x4A, 0x2E) * (LGUE3::R11On() ? CVarR11GripLift : CVarR10GripLift).GetValueOnGameThread());
			// (the forearm's iron cuff as the brand's fittings: at metal 0.85 it read as a black band)
			if (UMaterialInstanceDynamic* Cf = CuffMids[Hand]; Cf && LGUE3::R11On())
			{
				Cf->SetVectorParameterValue(TEXT("Color"), Lin(0x4A, 0x44, 0x40) * CVarR11FitLift.GetValueOnGameThread());
				Cf->SetScalarParameterValue(TEXT("Metallic"), 0.35f);
				Cf->SetScalarParameterValue(TEXT("Roughness"), 0.55f);
			}
		}
		// a blade skin recolours the edge band and the vent (the shape, reach and timing never change)
		if (FLinearColor Tint; !bBrandV2 && LGShopRuntime::BladeTint(Tint))
		{
			if (UMaterialInstanceDynamic* E = EdgeMids[Hand])
			{
				E->SetVectorParameterValue(TEXT("RootColor"), Tint * 1.2f * Eg);
				E->SetVectorParameterValue(TEXT("MidColor"), Tint * 1.8f * Eg);
				E->SetVectorParameterValue(TEXT("TipColor"), (Tint * 1.6f + FLinearColor(0.3f, 0.3f, 0.3f)) * Eg);
			}
			if (VentMids[Hand]) VentMids[Hand]->SetVectorParameterValue(TEXT("Color"), Tint * 1.7f * Vg);
			if (UMaterialInstanceDynamic* Cm = ChainMids[Hand]) Cm->SetVectorParameterValue(TEXT("HotColor"), Tint);
		}
		ApplySkin(Hand);
		// (while they are being made the fire has the last word: a bought skin's own rest and heat would cool the iron that is red-hot)
		if (bSkin && Forge.bGlows) ApplyBladeGlow(Hand);
		return;
	}
	const bool bLook = CVarBladeLook.GetValueOnGameThread() != 0;
	const float G = bLook ? CVarEdgeGain.GetValueOnGameThread() : 1.f, V = bLook ? CVarVentGain.GetValueOnGameThread() : 1.f;
	if (IronMids[Hand]) IronMids[Hand]->SetVectorParameterValue(TEXT("Color"), bLook ? FLinearColor(0.0080f, 0.0060f, 0.0048f) : FLinearColor(0.07f, 0.06f, 0.055f));
	if (UMaterialInstanceDynamic* E = EdgeMids[Hand])
	{
		E->SetVectorParameterValue(TEXT("RootColor"), bLook ? FLinearColor(1.2f, 0.12f, 0.03f) * G : FLinearColor(1.4f, 0.18f, 0.05f));
		E->SetVectorParameterValue(TEXT("MidColor"), bLook ? FLinearColor(2.2f, 0.55f, 0.07f) * G : FLinearColor(2.6f, 0.62f, 0.09f));
		E->SetVectorParameterValue(TEXT("TipColor"), bLook ? FLinearColor(2.4f, 1.25f, 0.3f) * G : FLinearColor(2.6f, 2.2f, 1.35f));
	}
	if (VentMids[Hand]) VentMids[Hand]->SetVectorParameterValue(TEXT("Color"), bLook ? FLinearColor(1.7f, 0.45f, 0.06f) * V : FLinearColor(2.6f, 1.32f, 0.65f));
	if (CuffMids[Hand]) CuffMids[Hand]->SetVectorParameterValue(TEXT("Color"), bLook ? FLinearColor(0.02f, 0.016f, 0.013f) : FLinearColor(0.07f, 0.06f, 0.055f));
	if (UMaterialInstanceDynamic* M = ChainMids[Hand])
	{
		// (dark rusty iron; the hot end's intensity)
		M->SetVectorParameterValue(TEXT("Color"), bLook ? FLinearColor(0.03f, 0.021f, 0.016f) : FLinearColor(0.07f, 0.06f, 0.055f));
		M->SetScalarParameterValue(TEXT("HotIntensity"), bLook ? CVarChainHot.GetValueOnGameThread() * (LGUE3::R7On() ? 0.3f : 1.f) : 3.f);
	}
}

FVector ULGTetherComponent::BrandCentre(int32 Hand) const
{
	const UStaticMeshComponent* B = Hand >= 0 && Hand < 2 ? Brands[Hand].Get() : nullptr;
	if (!B) return FVector::ZeroVector;
	// the blade's middle, about 0.4 m from the ring along the brand
	return B->GetComponentLocation() + B->GetComponentQuat().RotateVector(BrandLong) * 40.f * static_cast<float>(B->GetComponentScale().X);
}

FString ULGTetherComponent::DescribeForQA() const
{
	FString S;
	for (int32 H = 0; H < 2; ++H)
	{
		const FChain& C = Chains[H];
		const float N = static_cast<float>(FMath::Max(1, ThrownLinks[H]));
		S += FString::Printf(TEXT("%shand %d: out %d heat %.2f, thrown links %d, warm %d (%.0f%%), by round 4's rule %d (%.0f%%), fingertip %.1f cm from the wrist, wrist turned %.2f"), H ? TEXT("; ") : TEXT(""), H, C.bOut, C.H, ThrownLinks[H],
			WarmLinks[H], 100.f * WarmLinks[H] / N, WarmLinksR4[H], 100.f * WarmLinksR4[H] / N, FistTip[H], GripTurn[H]);
		// (the forearm's wrap: shown, its middle's distance from the forearm's middle and its size)
		if (const UStaticMeshComponent* Wr = Wraps[H])
		{
			FVector W, E;
			const bool bArm = Forearm(H, W, E);
			const FVector Sc = Wr->GetComponentScale();
			S += FString::Printf(TEXT(", wrap shown %d, %.1f cm off the forearm's middle, %.1f cm across, %.1f cm long"), Wr->IsVisible() ? 1 : 0,
				bArm ? static_cast<float>(FVector::Dist(Wr->GetComponentLocation(), (W + E) * 0.5f)) : -1.f, static_cast<float>(Sc.X) * 100.f, static_cast<float>(Sc.Z) * 100.f);
		}
	}
	return S;
}

void ULGTetherComponent::SetHead(int32 Hand, bool bOut, const FVector& World)
{
	if (Hand < 0 || Hand > 1) return;
	if (bOut && !Chains[Hand].bOut) Chains[Hand].OutTime = 0.f;
	Chains[Hand].bOut = bOut;
	if (bOut) Chains[Hand].Head = World;
	else Chains[Hand].Rein.Reset();
}

void ULGTetherComponent::HoldHead(int32 Hand, bool bOn, const FVector& World, bool bTaut, const FVector& Via)
{
	if (Hand < 0 || Hand > 1) return;
	bHeld[Hand] = bOn;
	bHeldTaut[Hand] = bOn && bTaut;
	HeldAt[Hand] = World;
	HeldVia[Hand] = Via;
	if (!bOn) Chains[Hand].bOut = false;
}

FTransform ULGTetherComponent::StowXf(int32 Hand) const
{
	// flat across his back, the points down and out to the hips on the other side, clear of the hammer's haft (17 cm behind the spine)
	const USkeletalMeshComponent* Mesh = Body();
	if (!Mesh || Mesh->GetBoneIndex(TEXT("spine_03")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("neck_01")) == INDEX_NONE) return Brands[Hand] ? Brands[Hand]->GetComponentTransform() : FTransform::Identity;
	const FVector Chest = Mesh->GetBoneLocation(TEXT("spine_03"));
	const FVector Up = (Mesh->GetBoneLocation(TEXT("neck_01")) - Chest).GetSafeNormal();
	FVector Right = Mesh->GetBoneLocation(TEXT("upperarm_r")) - Mesh->GetBoneLocation(TEXT("upperarm_l"));
	Right = (Right - Up * (Right | Up)).GetSafeNormal();
	const FVector Back = FVector::CrossProduct(Up, Right).GetSafeNormal();   // (forward is right x up here, so this is behind him)
	const float Side = Hand == 0 ? 1.f : -1.f;
	// (from its ring behind his own shoulder down across the spine)
	const FVector Dir = (-Up * FMath::Cos(FMath::DegreesToRadians(35.f)) - Right * Side * FMath::Sin(FMath::DegreesToRadians(35.f))).GetSafeNormal();
	const FVector At = Chest + Up * 24.f + Right * Side * 15.f + Back * (22.f + 2.5f * Hand);
	return FTransform(FrameEdge(BrandLong, BrandEdge, Dir, Across(Dir, Right * Side, Up)), At, FVector(LGUE3::R6On() ? 1.1f : 1.f));
}

void ULGTetherComponent::PlaceNow()
{
	// the body was moved after this frame's tick (the way up places him on the neck once its bones are known): the chain, the
	// brands, the cuffs, the wraps, the gloves and the fists all stand in the world by themselves, so they are placed again
	if (!bVisible || !Body()) return;
	if (LGUE3::R6On()) PlaceGloves();
	if (LGUE3::R11On()) PlaceFists();
	for (int32 H = 0; H < 2; ++H)
	{
		FChain& C = Chains[H];
		if (bHeld[H]) { C.bOut = true; C.Head = HeldAt[H]; }
		const FVector Hand = HandLocation(H);
		if (C.Pos.Num() != Nodes) { C.Pos.Init(Hand, Nodes); C.Prev = C.Pos; }
		C.Pos[0] = C.Prev[0] = Hand;
		C.Pos.Last() = C.Prev.Last() = C.bOut ? C.Head : Hand;
		DrawChain(H, C, Hand);
	}
}

void ULGTetherComponent::SetHaul(int32 Hand, float Size, float Glow)
{
	if (Hand < 0 || Hand > 1) return;
	Chains[Hand].Size = FMath::Clamp(Size, 0.5f, 3.f);
	Chains[Hand].LeastGlow = FMath::Clamp(Glow, 0.f, 1.f);
	Chains[Hand].Rein.Reset();
}

void ULGTetherComponent::SetWindup(int32 Hand, bool bOn)
{
	if (Hand >= 0 && Hand <= 1) Chains[Hand].bWind = bOn;
}

void ULGTetherComponent::BrandHit(const FVector& At)
{
	if (LGUE3::R8On())
	{
		// (spec v2 11): one burst of 20 hard-edged streaks, nothing else: a cone of 70 degrees round the blow
		// reflected off the foe (back toward Arin), biased up 0.4; 3-7 m/s, 6 m/s2 down, 0.25-0.45 s; and one point light
		if (!bVisible) return;
		LastHitAt = GetWorld()->GetTimeSeconds();
		LastHitPos = At;
		const FVector Blow = (At - GetOwner()->GetActorLocation()).GetSafeNormal2D();
		const FVector Axis = (-Blow + FVector(0.f, 0.f, 0.4f)).GetSafeNormal();
		for (int32 K = 0; K < 20; ++K)
		{
			FSpark S;
			S.P = At;
			S.V = FMath::VRandCone(Axis, FMath::DegreesToRadians(70.f)) * FMath::FRandRange(300.f, 700.f);
			S.Life = FMath::FRandRange(0.25f, 0.45f);
			S.bStreak = true;
			S.Size = 2.5f;
			S.Gravity = 600.f;
			Sparks.Add(S);
		}
		for (int32 K = 0; K < HitLights.Num(); ++K)
			if (HitLightLeft[K] <= 0.f && HitLights[K])
			{
				// (0.45 m back toward Arin and 0.25 m up, on the people's channel only: at the contact it laid an orange
				// pool on the snow under the foe)
				if (LGUE3::R10On())
				{
					HitLights[K]->LightingChannels.bChannel0 = false;
					HitLights[K]->LightingChannels.bChannel1 = true;
					HitLights[K]->SetWorldLocation(At - Blow * 45.f + FVector(0.f, 0.f, 25.f));
					HitLights[K]->MarkRenderStateDirty();
				}
				else HitLights[K]->SetWorldLocation(At);
				HitLights[K]->SetVisibility(true);
				HitLightLeft[K] = 0.08f;
				break;
			}
		return;
	}
	if (bVisible && HitSparksSystem) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, HitSparksSystem, At, FRotator::ZeroRotator, FVector(1.f), true, true, ENCPoolMethod::AutoRelease);
}

void ULGTetherComponent::HookLine(int32 Hand, AActor* Target, float Seconds)
{
	if (Hand < 0 || Hand > 1) return;
	Chains[Hand].HookTarget = Target;
	Chains[Hand].HookLeft = Seconds;
}

void ULGTetherComponent::Yank(AActor* Who, const FVector& To, float Seconds)
{
	if (!Who) return;
	Yanks.RemoveAll([Who](const FYank& Y) { return Y.Who.Get() == Who; });
	Yanks.Add(FYank{ Who, To, FMath::Max(0.02f, Seconds) });
}

bool ULGTetherComponent::IsYanking(const AActor* Who) const
{
	return Yanks.ContainsByPredicate([Who](const FYank& Y) { return Y.Who.Get() == Who; });
}

void ULGTetherComponent::SetTethersVisible(bool bInVisible)
{
	bVisible = bInVisible;
	for (int32 H = 0; H < 2; ++H)
	{
		if (Links[H]) Links[H]->SetVisibility(bInVisible);
		if (Brands[H]) Brands[H]->SetVisibility(bInVisible && !Forge.bBladesAway);
		if (Trails[H]) Trails[H]->SetVisibility(bInVisible);
		if (Cuffs[H]) Cuffs[H]->SetVisibility(bInVisible && !Forge.bCuffsAway);
		if (Lights[H] && !bInVisible && Forge.Lamp[H] <= 0.f) Lights[H]->SetVisibility(false);
	}
}

void ULGTetherComponent::StepChain(FChain& C, const FVector& Hand, float Dt)
{
	const int32 N = C.Pos.Num();
	if (N < 2) return;
	if (Dt > 0.f)
	{
		const FVector V = C.bOut && !C.LastHead.IsZero() ? (C.Head - C.LastHead) / Dt : FVector::ZeroVector;
		C.HeadVel = FMath::Lerp(C.HeadVel, V, 0.35f);
		C.LastHead = C.bOut ? C.Head : FVector::ZeroVector;
	}
	// thrown: the head is pinned to the move path and the links settle on a slightly slack, sagging line;
	// in the hand (v12): the chain is wound on the forearm, so the simulated line gathers at the hand and pays out from
	// there on the next throw (nothing hangs below the fist)
	const FVector Head = C.bOut ? C.Head : Hand;
	// loop 19: 5% slack (was 1.5%) so the links trail the head through a swing ("a perfectly straight chain snaps out")
	const float Len = FVector::Dist(Hand, Head), Seg = Len / (N - 1) * (C.bOut ? 1.07f : 1.f);
	// loop 29: a thrown chain droops under its own weight
	const FVector Gravity(0, 0, -980.f * (C.bOut ? 0.8f : 1.f));
	for (int32 I = 1; I < N - 1; ++I)
	{
		const FVector V = (C.Pos[I] - C.Prev[I]) * 0.9f;
		C.Prev[I] = C.Pos[I];
		C.Pos[I] += V + Gravity * Dt * Dt;
	}
	C.Pos[0] = C.Prev[0] = Hand;
	C.Pos[N - 1] = C.Prev[N - 1] = Head;
	for (int32 Iter = 0; Iter < 10; ++Iter)
	{
		for (int32 I = 0; I < N - 1; ++I)
		{
			const FVector D = C.Pos[I + 1] - C.Pos[I];
			const float L = D.Size();
			if (L < 1e-3f) continue;
			const FVector Fix = D * (0.5f * (L - Seg) / L);
			if (I > 0) C.Pos[I] += Fix;
			if (I + 1 < N - 1) C.Pos[I + 1] -= Fix;
		}
		// a taut throw: pull the middle toward the straight line so a whip reads as a whip, not a rope
		if (C.bOut)
			for (int32 I = 1; I < N - 1; ++I)
				C.Pos[I] = FMath::Lerp(C.Pos[I], FMath::Lerp(Hand, Head, float(I) / (N - 1)), 0.025f);
	}
	// in the hand nothing hangs: the gathered line sits at the fist
	if (!C.bOut)
		for (int32 I = 1; I < N - 1; ++I) C.Pos[I] = C.Prev[I] = FMath::Lerp(C.Pos[I], Hand, 0.5f);
}

int32 ULGTetherComponent::AddCoil(int32 Hand, const FChain& C, TArray<FTransform>& Xf, TArray<float>& Hot, int32 Budget)
{
	FVector Wrist, Elbow;
	if (!Forearm(Hand, Wrist, Elbow) || Budget <= 0 || C.Turns <= 0.05f) return 0;
	const FVector Axis = (Elbow - Wrist).GetSafeNormal();
	const float Arm = static_cast<float>(FVector::Dist(Wrist, Elbow));
	const bool bR11 = LGUE3::R11On();
	// (spec 5.2: the coil stops short of the cuff, so the 7 cm iron cuff shows bare below the elbow)
	const float CuffEnd = FMath::Max(CoilFromWrist + 4.f, Arm - CoilBelowElbow);
	const float S0 = CoilFromWrist, S1 = bR11 ? FMath::Max(S0 + 6.f, CuffEnd - CVarR11CuffGap.GetValueOnGameThread()) : CuffEnd;
	const AActor* Owner = GetOwner();
	const FVector U = Across(Axis, Owner->GetActorForwardVector(), FVector::UpVector);
	const FVector V = FVector::CrossProduct(Axis, U).GetSafeNormal() * (Hand == 0 ? 1.f : -1.f);
	// the helix, sampled finely, then a link every pitch along it; it ends at the cuff's end whatever the turns
	auto At = [&](float T)
	{
		const float Ang = 2.f * PI * C.Turns * T;
		// (spec v2 5.2: the coil 13-16 cm across outside, wound on the leather wrap (6 cm out): link centres 6.2 ->
		// 6.6 cm out, every other link lying flat and the others leaning 12 degrees off flat, so 1.6 cm stands proud)
		const float R = bR11 ? CVarR11CoilFlat.GetValueOnGameThread() : LGUE3::R8On() ? FMath::Lerp(6.2f, 6.6f, T) : FMath::Lerp(CoilR0, CoilR1, T);
		return Wrist + Axis * FMath::Lerp(S0, S1, T) + (U * FMath::Cos(Ang) + V * FMath::Sin(Ang)) * R;
	};
	constexpr int32 Steps = 96;
	TArray<FVector> P;
	P.Reserve(Steps + 1);
	for (int32 K = 0; K <= Steps; ++K) P.Add(At(static_cast<float>(K) / Steps));
	const float Pitch = LinkPitch * LinkScale;
	float Along = 0.f, Next = Pitch * 0.5f;
	int32 Placed = 0;
	// (V2: the coil is the wound mesh on the forearm; no instanced links round it, only the cuff placed below)
	for (int32 K = 0; K < Steps && Placed < Budget && !CoilMesh; ++K)
	{
		const FVector A = P[K], B = P[K + 1], Seg = B - A;
		const float Len = static_cast<float>(Seg.Size());
		if (Len < 0.01f) continue;
		const FVector Dir = Seg / Len;
		const FVector Radial = Across(Dir, (A - Wrist) - Axis * FVector::DotProduct(A - Wrist, Axis), FVector::UpVector);
		while (Next <= Along + Len && Placed < Budget)
		{
			FVector Up = (Placed % 2) ? Radial : FVector::CrossProduct(Radial, Dir).GetSafeNormal();
			if (LGUE3::R8On() && !(Placed % 2)) Up = (Radial * FMath::Cos(FMath::DegreesToRadians(12.f)) + FVector::CrossProduct(Radial, Dir).GetSafeNormal() * FMath::Sin(FMath::DegreesToRadians(12.f))).GetSafeNormal();
			FVector LinkAt = A + Dir * (Next - Along);
			if (bR11)
			{
				// (spec 8: each link turned 90 degrees from the last): odd links lie flat on the wrap, even links stand
				// out from it, leaning off the radial so the coil stays 13-16 cm across (laid every link flat, edge to
				// edge: a lattice gauntlet)
				const FVector Side = FVector::CrossProduct(Radial, Dir).GetSafeNormal();
				const float Lean = FMath::DegreesToRadians(CVarR11CoilLean.GetValueOnGameThread());
				const bool bFlat = (Placed % 2) != 0;
				Up = bFlat ? Radial : (Side * FMath::Cos(Lean) + Radial * FMath::Sin(Lean)).GetSafeNormal();
				const FVector OnAxis = Wrist + Axis * FVector::DotProduct(LinkAt - Wrist, Axis);
				LinkAt = OnAxis + Radial * (bFlat ? CVarR11CoilFlat : CVarR11CoilStand).GetValueOnGameThread();
			}
			Xf.Add(FTransform(Frame(LinkLong, LinkFlat, Dir, Up), LinkAt, FVector(LinkScale)));
			// (half the spec's 0.05 crawl: at the coil's close range it read as polished copper links)
			// (the coil cold: round 9's hotter chain colour lit its 0.05 into orange lumps on the forearm)
			Hot.Add(bR11 ? (C.bOut ? CVarR10ChainCold.GetValueOnGameThread() : CVarR11CoilHeat.GetValueOnGameThread()) : LGUE3::R10On() ? CVarR10ChainCold.GetValueOnGameThread() : LGUE3::R9On() ? 0.f : LGUE3::R8On() ? CoilHeat : CoilHeat * (CVarBladeLook.GetValueOnGameThread() != 0 ? 0.5f : 1.f) * (Heat > 1.f ? 1.6f : 1.f));
			++Placed;
			Next += Pitch;
		}
		Along += Len;
	}
	// the cuff over the coil's upper end, 4 cm below the elbow
	if (Cuffs[Hand])
	{
		const FVector Mid = Wrist + Axis * (bR11 ? CuffEnd - 3.5f : S1 - 0.5f);
		Cuffs[Hand]->SetWorldLocationAndRotation(Mid, Frame(CuffAxis, Across(CuffAxis, FVector::UpVector, FVector::RightVector), Axis, U));
	}
	return Placed;
}

void ULGTetherComponent::DrawChain(int32 Hand, FChain& C, const FVector& HandPos)
{
	UInstancedStaticMeshComponent* L = Links[Hand];
	// (the carried coil lit by the brands' key from the viewer, channel 2; a thrown chain is not: lit, its rust
	// read too bright over 80 on R, and its rust floor glow carries it as in round 10)
	if (L && LGUE3::R11On() && L->LightingChannels.bChannel2 == C.bOut)
	{
		L->LightingChannels.bChannel2 = !C.bOut;
		L->MarkRenderStateDirty();
	}
	if (!L) return;
	const int32 Count = MaxLinks;   // (the room it has; what of it is in the component now: below)
	TArray<FTransform> Xf;
	TArray<float> Hot;
	Xf.Reserve(Count);
	Hot.Reserve(Count);
	if (Count == Nodes - 1)
	{
		// fallback (no forged link mesh): one stretched engine cylinder per Verlet segment
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector A = C.Pos[I], B = C.Pos[I + 1], Dir = B - A;
			const float Len = FMath::Max(Dir.Size(), 0.1f);
			const bool bShown = C.bOut || I < 3;
			Xf.Add(FTransform(FRotationMatrix::MakeFromZ(Dir / Len).Rotator(), (A + B) * 0.5f, bShown ? FVector(LinkRadius / 50.f, LinkRadius / 50.f, Len / 100.f) : FVector(0.001f)));
		}
	}
	else
	{
		// v12: the coil round the forearm first (3.5 turns in the hand, 1.5 while the brand is out), then, thrown, forged
		// links every LinkPitch along the curve from the hand to the brand, each turned 90 degrees from the last
		AddCoil(Hand, C, Xf, Hot, Count);
		// (the chain a man hangs on is drawn heavier: at the play lens's distance the fine links were not seen at all; SetHaul's
		// size for the chain that hauls him behind the war-beast, the heavier of the two where both ask)
		const float LinkSize = LinkScale * (!C.bOut ? 1.f : bHeld[Hand] && !Forge.bGlows ? FMath::Max(C.Size, 1.6f) : C.Size), Pitch = LinkPitch * LinkSize;
		float Along = 0.f, Next = Pitch * 0.5f;
		// loop 26: the drawn chain bows behind a moving head like a whip (the hits keep the straight segment): each
		// node pushed against the head's motion across the chain, sin-shaped along it, up to 12% of the length
		TArray<FVector> Pts = C.Pos;
		const bool bR8 = LGUE3::R8On();
		if (C.bOut && bHeld[Hand] && bHeldTaut[Hand] && Pts.Num() > 1)
		{
			// (his whole weight on it: no bow in it)
			const FVector H0 = Pts[0], H1 = Pts.Last();
			Pts.Reset();
			Pts.Add(H0);
			if (!HeldVia[Hand].IsZero() && FVector::Dist(HeldVia[Hand], H0) > 3.f && FVector::Dist(HeldVia[Hand], H1) > 3.f) Pts.Add(HeldVia[Hand]);
			Pts.Add(H1);
		}
		else if (C.bOut && C.Rein.Num() > 1)
		{
			Pts = C.Rein;
			Pts[0] = C.Pos[0];
		}
		else if (C.bOut && Pts.Num() > 2 && bR8)
		{
			// (blade spec v2, 9): the chain drawn as one smooth bow off the straight hand-to-brand line, its depth (the
			// sag ratio: the bow's height over the line's length) and side set by the move class and phase: lashes bowed
			// behind the swing, slams over the top then near-straight onto the ground, thrusts a taut spear line, spins a
			// trailing droop (the brand lagging the radial line by about 9 degrees), every return hanging
			const FVector H0 = Pts[0], H1 = Pts.Last();
			const FVector Chord = H1 - H0;
			const float ChordLen = static_cast<float>(Chord.Size());
			const FVector Dir = ChordLen > 1.f ? Chord / ChordLen : FVector::ForwardVector;
			auto Perp = [&](const FVector& V) { const FVector Pp = V - Dir * FVector::DotProduct(V, Dir); return Pp.SizeSquared() > 1e-4f ? Pp.GetSafeNormal() : FVector::ZeroVector; };
			const float Radial = static_cast<float>(FVector::DotProduct(C.HeadVel, Dir));
			const FVector AcrossV = C.HeadVel - Dir * Radial;
			const FVector Down = Perp(FVector::DownVector), Trail = Perp(-AcrossV);
			const bool bBack = Radial < -150.f, bAtReach = FMath::Abs(Radial) < 150.f && AcrossV.Size() < 300.f;
			float Ratio = 0.09f;
			FVector Bow = Trail.IsZero() ? Down : Trail;
			const int32 K = KindNow[Hand];
			if (K == static_cast<int32>(LGCore::EPathKind::Thrust))
			{
				Ratio = bBack ? 0.11f : bAtReach ? 0.05f : 0.025f;
				Bow = Down;
			}
			else if (K == static_cast<int32>(LGCore::EPathKind::Slam) || K == static_cast<int32>(LGCore::EPathKind::Rise))
			{
				if (bBack) { Ratio = 0.13f; Bow = Down; }
				else if (C.HeadVel.Z > 50.f || H1.Z > H0.Z + 40.f) { Ratio = 0.07f; Bow = Perp(FVector::UpVector); }
				else { Ratio = 0.035f; Bow = Trail.IsZero() ? Down : Trail; }
			}
			else if (bSpin[Hand])
			{
				Ratio = 0.05f;
				Bow = (Trail.IsZero() ? Down : (Trail * 0.85f + Down * 0.5f)).GetSafeNormal();
			}
			else
			{
				// a lash (and any other path)
				Ratio = bBack ? 0.14f : bAtReach ? 0.075f : 0.09f;
				if (bBack) Bow = Down;
			}
			if (Bow.IsZero()) Bow = Down.IsZero() ? FVector::CrossProduct(Dir, FVector::RightVector).GetSafeNormal() : Down;
			const int32 N = 33;
			TArray<FVector> Q;
			Q.Reserve(N);
			for (int32 I = 0; I < N; ++I)
			{
				const float U = static_cast<float>(I) / (N - 1);
				Q.Add(FMath::Lerp(H0, H1, U) + Bow * (Ratio * ChordLen * FMath::Sin(PI * U)));
			}
			Pts = MoveTemp(Q);
		}
		else if (C.bOut && Pts.Num() > 2)
		{
			const FVector ChainDir = (Pts.Last() - Pts[0]).GetSafeNormal();
			const float ChainLen = static_cast<float>(FVector::Dist(Pts.Last(), Pts[0]));
			const FVector AcrossVel = C.HeadVel - ChainDir * FVector::DotProduct(C.HeadVel, ChainDir);
			const float Amount = FMath::Min(0.12f * ChainLen, static_cast<float>(AcrossVel.Size()) * 0.018f);
			const FVector Bow = -AcrossVel.GetSafeNormal() * Amount;
			for (int32 K = 1; K + 1 < Pts.Num(); ++K) Pts[K] += Bow * FMath::Sin(PI * K / (Pts.Num() - 1));
			// loop 41: a whip wave runs from the hand to the head as the chain leaves and dies out over ~0.35 s
			// (loops 31-40: "at t+0.1 the chain goes rigid as a straight bar, no whip or arc"): one and a half waves along
			// the chain, mostly up-down with a little sideways, fading at both ends
			// (loop 48: 0.22 -> 0.34 s and 9 -> 13% of the length: loops 44-47 still read "a rigid straight bar")
			const bool bR7 = LGUE3::R7On();
			// (a gentle whip stays on after the throw's wave, a third of it: round 6's chain went dead straight)
			const float Decay = bR7 ? FMath::Max(FMath::Exp(-C.OutTime / 0.34f), 0.35f) : FMath::Exp(-C.OutTime / 0.34f);
			const bool bR6 = LGUE3::R6On();
			if (bR7)
			{
				// the chain's own weight: it sags below the line from the hand to the brand, most at its middle
				const float Sag = FMath::Min(0.06f * ChainLen, 42.f);
				for (int32 K = 1; K + 1 < Pts.Num(); ++K) Pts[K].Z -= Sag * FMath::Sin(PI * K / (Pts.Num() - 1));
			}
			if (Decay > 0.02f)
			{
				FVector Side = FVector::CrossProduct(ChainDir, FVector::UpVector).GetSafeNormal();
				const FVector Up = FVector::CrossProduct(Side, ChainDir).GetSafeNormal();
				// (half a wave travelling out, 8% of the length: the 1.5 waves at 13% drew sharp zig-zag "M" kinks)
				const float Amp = FMath::Min((bR6 ? 0.08f : 0.13f) * ChainLen, bR6 ? 45.f : 70.f) * Decay;
				const float Waves = bR6 ? 0.5f : 1.5f;
				for (int32 K = 1; K + 1 < Pts.Num(); ++K)
				{
					const float U = static_cast<float>(K) / (Pts.Num() - 1);
					const float Wave = FMath::Sin(2.f * PI * (Waves * U - 3.2f * C.OutTime)) * FMath::Sin(PI * U);
					Pts[K] += (Up * 0.85f + Side * 0.35f) * (Amp * Wave);
				}
			}
			if (bR6 && Pts.Num() > 3)
			{
				// the nodes smoothed (two passes, the ends held) and the line through them a Catmull-Rom curve, four
				// samples a span: the links follow a curve that sags and whips, never a corner at a node
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					TArray<FVector> Q = Pts;
					for (int32 K = 1; K + 1 < Pts.Num(); ++K) Q[K] = Pts[K] * 0.5f + (Pts[K - 1] + Pts[K + 1]) * 0.25f;
					Pts = Q;
				}
				TArray<FVector> Curve;
				Curve.Reserve(Pts.Num() * 4);
				for (int32 K = 0; K + 1 < Pts.Num(); ++K)
				{
					const FVector& P0 = Pts[FMath::Max(0, K - 1)];
					const FVector& P1 = Pts[K];
					const FVector& P2 = Pts[K + 1];
					const FVector& P3 = Pts[FMath::Min(Pts.Num() - 1, K + 2)];
					for (int32 T = 0; T < 4; ++T)
					{
						const float U = T / 4.f, U2 = U * U, U3 = U2 * U;
						Curve.Add(0.5f * ((2.f * P1) + (-P0 + P2) * U + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * U2 + (-P0 + 3.f * P1 - 3.f * P2 + P3) * U3));
					}
				}
				Curve.Add(Pts.Last());
				Pts = MoveTemp(Curve);
			}
		}
		ThrownLinks[Hand] = WarmLinks[Hand] = WarmLinksR4[Hand] = 0;
		const bool bR10Chain = LGUE3::R10On();
		// (a bought blade's links burn in its own colour, enough to be seen from the play lens; as a rein in the sun they stay iron)
		const float Cold = !bSkin ? CVarR10ChainCold.GetValueOnGameThread() : C.Rein.Num() > 1 ? 0.5f * Skin.LinkLeast : Skin.LinkLeast;
		const bool bLook = CVarBladeLook.GetValueOnGameThread() != 0;
		const float Floor = bLook ? CVarChainFloor.GetValueOnGameThread() : 0.15f, HotGain = bR8 ? CVarR8ChainHot.GetValueOnGameThread() : bLook ? CVarChainHot.GetValueOnGameThread() * (LGUE3::R7On() ? 0.3f : 1.f) : 3.f;
		if (C.bOut)
		{
			// v12 heat along the chain: the last 1.2 m glows (max(0.15, 1 - d / 120 cm) * H, d from the brand back), the
			// rest stays dark iron with a faint warmth
			// (the rest stays dark iron: a floor of 0.02, not 0.15, at an intensity of 1.6, not 3: at 0.45 every link of
			// a thrown chain read lit, "an orange wavy rope", and the brand was lost at its end)
			float Total = 0.f;
			for (int32 I = 0; I + 1 < Pts.Num(); ++I) Total += static_cast<float>(FVector::Dist(Pts[I], Pts[I + 1]));
			// through the play lens, a link within 0.9 m of it, or one whose line to
			// Arin's chest passes within 40 cm of it, is not drawn: in the Cyclone a chain ran under the play lens to a brand
			// behind it and read as a chain hanging straight down from the fist. (Only the play lens: a framed close shot of
			// the chain, 1.2 m off it, or a cutscene's camera keeps every link)
			bool bNearFade = false;
			FVector Cam = FVector::ZeroVector, Chest = HandPos;
			if (LGUE3::R11On())
				if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager && PC->GetViewTarget() == GetOwner())
				{
					bNearFade = true;
					Cam = PC->PlayerCameraManager->GetCameraLocation();
					Chest = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 40.f);
				}
			for (int32 I = 0; I + 1 < Pts.Num() && Xf.Num() < Count; ++I)
			{
				const FVector A = Pts[I], B = Pts[I + 1], Seg = B - A;
				const float Len = Seg.Size();
				if (Len < 0.01f) continue;
				const FVector Dir = Seg / Len;
				// an up that does not flip along the chain: world up, or forward when the chain hangs vertical
				const FVector Ref = FMath::Abs(Dir.Z) > 0.9f ? FVector::ForwardVector : FVector::UpVector;
				const FVector Side = FVector::CrossProduct(Dir, Ref).GetSafeNormal();
				while (Next <= Along + Len && Xf.Num() < Count)
				{
					const FVector P = A + Dir * (Next - Along);
					const FVector Up = (Xf.Num() % 2) ? Side : FVector::CrossProduct(Side, Dir);
					const bool bFade = bNearFade && (FVector::DistSquared(P, Cam) < 90.f * 90.f || FMath::PointDistToSegment(Cam, P, Chest) < 40.f);
					Xf.Add(FTransform(Frame(LinkLong, LinkFlat, Dir, Up), P, FVector(bFade ? 0.001f : LinkSize)));
					float Glow = 1.f - (Total - Next) / HotReach;
					// (the warmth falls off as a cube over the last 1.2 m, at 0.3 of round 6's brightness: dark iron warming toward the brand, not a
					// run of glowing orange links)
					if (LGUE3::R7On()) Glow = FMath::Pow(FMath::Max(0.f, Glow), 3.f);
					// (spec v2 7: H (1 - d / 1.2 m)^2.2, cold beyond 1.2 m: links 1-7 glow, 8-16 fade, 17 on cold iron)
					if (bR8) Glow = FMath::Pow(FMath::Max(0.f, 1.f - (Total - Next) / HotReach), 2.2f);
					// (a steeper fall and a rust floor: orange at the brand to rust over about ten links, never black)
					if (bR10Chain) Glow = FMath::Pow(Glow, CVarR10ChainPow.GetValueOnGameThread());
					// (a rein is not thrown: the end at the lying blade keeps a third of its heat, no bright knot at the horn)
					if (C.Rein.Num() > 1) Glow *= 0.33f;
					Hot.Add(FMath::Max(C.LeastGlow, bR10Chain ? FMath::Max(Cold, Glow * C.H) : (bR8 ? Glow : FMath::Max(Floor, Glow)) * C.H));
					++ThrownLinks[Hand];
					WarmLinks[Hand] += Hot.Last() * HotGain >= WarmEmissive;
					WarmLinksR4[Hand] += FMath::Max(0.15f, Glow) * C.H * 3.f >= WarmEmissive;
					Next += Pitch;
				}
				Along += Len;
			}
		}
		Drawn[Hand] = C.bOut ? Pts : TArray<FVector>();
		// (only the links it shows, LGFrameBudget.h LinksKept; a chain with none, the brand in his hand, isn't drawn. In
		// the first seconds of a level it has its sixteen, tiny in the hand as before: what the graphics chip needs for it is
		// made then, not in the frame of the first throw)
		const bool bRest = CVarChainRest.GetValueOnGameThread() != 0;
		const int32 Shown = GetOwner()->GetGameTimeSinceCreation() < 3.f ? FMath::Max(1, Xf.Num()) : Xf.Num();
		const int32 Have = L->GetInstanceCount(), Keep = bRest ? LGCore::FrameBudget::LinksKept(Shown, Have, Count) : Count;
		if (const bool bShow = bVisible && Keep > 0; L->GetVisibleFlag() != bShow) L->SetVisibility(bShow);
		if (bRest && Keep == 0)
		{
			if (Have > 0) L->ClearInstances();   // (nothing left that could show where the last throw was)
			PlaceBrand(Hand, C);
			return;
		}
		while (Xf.Num() < Keep) { Xf.Add(FTransform(FQuat::Identity, HandPos, FVector(0.001f))); Hot.Add(0.f); }
		if (Have != Keep)
		{
			L->ClearInstances();
			L->AddInstances(Xf, false, true, false);
		}
		for (int32 I = 0; I < Keep; ++I) L->SetCustomDataValue(I, 0, Hot[I], false);
	}
	L->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
	PlaceBrand(Hand, C);
}

void ULGTetherComponent::PlaceBrand(int32 Hand, FChain& C)
{
	UStaticMeshComponent* Brand = Brands[Hand];
	if (!Brand) return;
	if (!bCinderBrand)
	{
		const FVector Tip = C.Pos.Last(), Back = C.Pos[C.Pos.Num() - 2];
		const FVector Dir = (Tip - Back).GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
		const FVector Ref = FMath::Abs(Dir.Z) > 0.9f ? FVector::ForwardVector : FVector::UpVector;
		const FVector Up = FVector::CrossProduct(FVector::CrossProduct(Dir, Ref), Dir).GetSafeNormal();
		if (BrandMesh && BrandMesh->GetName() == TEXT("SM_Brand"))
		{
			Brand->SetWorldLocationAndRotation(Tip, Frame(BrandLong, BrandFlat, Dir, Up));
			Brand->SetWorldScale3D(FVector(C.bOut ? 1.15f : 1.f));
		}
		else
		{
			Brand->SetWorldLocationAndRotation(Tip, FRotationMatrix::MakeFromZ(Dir).Rotator());
			Brand->SetWorldScale3D(FVector(0.16f, 0.16f, 0.42f) * (C.bOut ? 1.f : 0.8f));
		}
		return;
	}
	const AActor* Owner = GetOwner();
	const FVector Fwd = Owner->GetActorForwardVector();
	FVector Wrist, Elbow;
	if (C.bOut && LGUE3::R8On())
	{
		// (blade spec v2, 10): the ring on the last link, the blade along the chain's end (a thrust's brand turned
		// 32 degrees off it, the right brand to the right), the edge toward where it flies, then rolled about its own length
		// by up to 45 degrees so its flat shows to the lens; 1.3 times its size, ramped over the first 0.06 s
		const TArray<FVector>& P = Drawn[Hand].Num() >= 2 ? Drawn[Hand] : C.Pos;
		const FVector Tip = P.Last(), Back = P[P.Num() - 2];
		FVector Dir = (Tip - Back).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
		if (bThrust[Hand])
		{
			const FVector Out = Owner->GetActorRightVector() * (Hand == 0 ? 1.f : -1.f);
			const FVector Side = (Out - Dir * FVector::DotProduct(Out, Dir)).GetSafeNormal();
			if (!Side.IsNearlyZero()) Dir = (Dir * FMath::Cos(FMath::DegreesToRadians(32.f)) + Side * FMath::Sin(FMath::DegreesToRadians(32.f))).GetSafeNormal();
		}
		const FVector SideV = C.HeadVel - Dir * FVector::DotProduct(C.HeadVel, Dir);
		const FVector Want = SideV.SizeSquared() > 150.f * 150.f ? SideV.GetSafeNormal() : Across(Dir, FVector::UpVector, Fwd);
		C.EdgeDir = Across(Dir, FMath::Lerp(C.EdgeDir, Want, 0.5f), Want);
		FQuat Q = FrameEdge(BrandLong, BrandEdge, Dir, C.EdgeDir);
		FVector Eye = Owner->GetActorLocation() - Fwd * 300.f;
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Flat = Q.RotateVector(BrandFlat);
		FVector View = Eye - Tip;
		View = (View - Dir * FVector::DotProduct(View, Dir)).GetSafeNormal();
		// (a blade that lies on something lies flat, whoever looks and however fast it is carried)
		const bool bLies = C.Rein.Num() > 1;
		if (bLies && !C.ReinLie.IsZero()) Dir = C.ReinLie;
		if (bLies) Q = FrameEdge(BrandLong, BrandEdge, Dir, Across(Dir, C.ReinEdge, FVector::UpVector));
		else if (!View.IsNearlyZero())
		{
			const FVector N = FVector::DotProduct(Flat, View) >= 0.f ? Flat : -Flat;
			const float Ang = FMath::Atan2(static_cast<float>(FVector::DotProduct(FVector::CrossProduct(N, View), Dir)), static_cast<float>(FVector::DotProduct(N, View)));
			const float Roll = FMath::Clamp(Ang, -FMath::DegreesToRadians(45.f), FMath::DegreesToRadians(45.f));
			Q = FQuat(Dir, Roll) * Q;
		}
		OutClock[Hand] += GetWorld()->GetDeltaSeconds();
		Brand->SetWorldLocationAndRotation(Tip, Q);
		Brand->SetWorldScale3D(FVector(bClipHands ? 1.1f : FMath::Lerp(1.1f, 1.3f, FMath::Clamp(OutClock[Hand] / 0.06f, 0.f, 1.f))));
		// (spec v2 12.1: the hand stays a closed fist on the chain's root: the knuckle line along the chain leaving it)
		GripTurn[Hand] = FMath::FInterpTo(GripTurn[Hand], bClipHands ? 0.f : 1.f, GetWorld()->GetDeltaSeconds(), 14.f);
		if (USkeletalMeshComponent* Mesh = Body())
			if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance()))
			{
				const FVector Root = P.Num() > 3 ? (P[2] - P[0]).GetSafeNormal() : Dir;
				Anim->GripAxisCS[Hand] = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Root);
				Anim->GripAxisWeight[Hand] = GripTurn[Hand];
			}
		GripAt[Hand] = HandLocation(Hand);
	}
	else if (C.bOut)
	{
		// thrown: the ring on the last link and the blade continuing the chain's line past the head, its edge toward
		// where the head is flying (up on a thrust, where the head only travels along the chain), at 1.15 scale
		const FVector Tip = C.Pos.Last(), Back = C.Pos[C.Pos.Num() - 2];
		const FVector Dir = (Tip - Back).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
		const FVector Side = C.HeadVel - Dir * FVector::DotProduct(C.HeadVel, Dir);
		const FVector Want = Side.SizeSquared() > 150.f * 150.f ? Side.GetSafeNormal() : Across(Dir, FVector::UpVector, Fwd);
		C.EdgeDir = Across(Dir, FMath::Lerp(C.EdgeDir, Want, 0.5f), Want);
		Brand->SetWorldLocationAndRotation(Tip, FrameEdge(BrandLong, BrandEdge, Dir, C.EdgeDir));
		Brand->SetWorldScale3D(FVector(1.15f));
		// the empty hand lets its wrist go
		GripTurn[Hand] = FMath::FInterpTo(GripTurn[Hand], 0.f, GetWorld()->GetDeltaSeconds(), 14.f);
		if (USkeletalMeshComponent* Mesh = Body())
			if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance())) Anim->GripAxisWeight[Hand] = GripTurn[Hand];
	}
	else if (Forearm(Hand, Wrist, Elbow))
	{
		// carried: gripped in the fist, the blade down and forward 30 degrees off vertical, its edge facing forward
		// UE-1: in a closed fist. Round 4 hung the handle under an open hand (the brand below the palm): now the fist turns at
		// the wrist (ULGAnimInstance's grip, up to 100 degrees) so its knuckle line, index to little finger, runs down the
		// wanted blade line, the fingers close round the handle, and the handle's middle (8.5 cm up the brand) sits in the
		// fist: across the knuckles' middle, 2.2 cm in toward the palm, the ring above the fist by the thumb
		const float Tilt = FMath::DegreesToRadians(30.f);
		const FVector Flat = (Fwd - FVector::UpVector * FVector::DotProduct(Fwd, FVector::UpVector)).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
		// (and 17 degrees out from the hip, so from the shoulder camera behind the blade clears the thigh and the
		// arm's own silhouette instead of hanging behind them)
		const bool bR8 = LGUE3::R8On();
		// (spec v2 3.2: 24 degrees out, the outward factor 0.385: (F 0.47, O 0.36, U -0.81))
		// (a wider splay, 27 / 30 / 33 degrees, scales the outward factor by the tangents' ratio)
		const float OutK = bR8 ? 0.385f * FMath::Tan(FMath::DegreesToRadians(CVarR8Splay.GetValueOnGameThread())) / FMath::Tan(FMath::DegreesToRadians(24.f)) : 0.3f;
		const FVector OutR6 = LGUE3::R6On() ? Owner->GetActorRightVector() * (Hand == 0 ? OutK : -OutK) : FVector::ZeroVector;
		FVector Want = (FVector::DownVector * FMath::Cos(Tilt) + Flat * FMath::Sin(Tilt) + OutR6).GetSafeNormal();
		// (spec v2 4.2): the guard's forward grip: the blade up out of the thumb side, 20 degrees out, no forward lean
		const FVector OutDir = Owner->GetActorRightVector() * (Hand == 0 ? 1.f : -1.f);
		const FVector GuardDir = (OutDir * 0.34f + FVector::UpVector * 0.94f).GetSafeNormal();
		const float Gw = bR8 && !bClipHands ? GuardW : 0.f;
		if (Gw > 0.001f) Want = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Want, GuardDir), Gw).RotateVector(Want).GetSafeNormal();
		FVector Dir = Want;
		const FVector ArmDown = (Wrist - Elbow).GetSafeNormal();
		FVector Palm = Wrist + ArmDown * 7.f;
		const bool bFist = CVarBladeLook.GetValueOnGameThread() != 0;
		if (USkeletalMeshComponent* Mesh = Body())
		{
			const TCHAR* Side = Hand == 0 ? TEXT("r") : TEXT("l");
			const FName Middle(*FString::Printf(TEXT("middle_01_%s"), Side)), Index(*FString::Printf(TEXT("index_01_%s"), Side)), Pinky(*FString::Printf(TEXT("pinky_01_%s"), Side));
			const FName Tip(*FString::Printf(TEXT("middle_03_%s"), Side));
			ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance());
			if (Mesh->GetBoneIndex(Middle) != INDEX_NONE) Palm = FMath::Lerp(Wrist, HandBone(Mesh, Middle), 0.55f);
			if (Mesh->GetBoneIndex(Index) != INDEX_NONE && Mesh->GetBoneIndex(Pinky) != INDEX_NONE)
			{
				const FVector Pi = HandBone(Mesh, Index), Pp = HandBone(Mesh, Pinky);
				const FVector PalmLine = (Pp - Pi).GetSafeNormal();
				if (!bFist)
				{
					if (!PalmLine.IsNearlyZero()) Dir = (Dir * 0.65f + PalmLine * 0.35f).GetSafeNormal();
				}
				else if (!PalmLine.IsNearlyZero())
				{
					// the handle runs along the turned knuckle line, a quarter of the way back to the wanted line
					// (exactly the spec's line; the guard's knuckle line runs the other way, the blade out of the thumb side)
					// (his hands the clip's: along the knuckles as they are, the point out by the little finger)
					Dir = bClipHands ? PalmLine : bR8 ? (Forge.Turn < 1.f ? FMath::Lerp(PalmLine, Want, Forge.Turn).GetSafeNormal() : Want) : (PalmLine * 0.75f + Want * 0.25f).GetSafeNormal();
					const FVector Knuckles = (Pi + Pp) * 0.5f;
					FVector In = FVector::CrossProduct(Knuckles - Wrist, Pp - Pi).GetSafeNormal();
					if (Hand == 0) In = -In;
					if (Anim) In *= Anim->GripPalmSign;
					Palm = Knuckles + In * 2.2f + (Knuckles - Wrist).GetSafeNormal() * 1.f;
				}
			}
			if (Anim)
			{
				GripTurn[Hand] = FMath::FInterpTo(GripTurn[Hand], bFist && bVisible && !bClipHands ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), 10.f);
				// (in the guard the knuckle line runs down, index on top, so the blade leaves by the thumb)
				const FVector Knuckle = bR8 && Gw > 0.5f ? -Want : Want;
				Anim->GripAxisCS[Hand] = Mesh->GetComponentTransform().InverseTransformVectorNoScale(Knuckle);
				Anim->GripAxisWeight[Hand] = GripTurn[Hand];
			}
			if (Mesh->GetBoneIndex(Tip) != INDEX_NONE) FistTip[Hand] = static_cast<float>(FVector::Dist(HandBone(Mesh, Tip), Wrist));
		}
		// (the edge forward but turned 25 degrees out from the body, so the flat shows to the shoulder camera
		// behind: edge-on from behind, the carried brand read as a thin dark-red rod)
		const FVector Out = Owner->GetActorRightVector() * (Hand == 0 ? 1.f : -1.f);
		const float Turn = LGUE3::R6On() ? FMath::DegreesToRadians(25.f) : 0.f;
		C.EdgeDir = Across(Dir, Fwd * FMath::Cos(Turn) + Out * FMath::Sin(Turn), FVector::UpVector);
		// (spec v2 4.2: in the guard the flats face the foe, the edge outward)
		if (LGUE3::R8On() && GuardW > 0.001f) C.EdgeDir = Across(Dir, FMath::Lerp(C.EdgeDir, Out, GuardW), Out);
		Brand->SetWorldLocationAndRotation(Palm - Dir * 8.5f, FrameEdge(BrandLong, BrandEdge, Dir, C.EdgeDir));
		Brand->SetWorldScale3D(FVector(LGUE3::R6On() ? 1.1f : 1.f));
		if (StowNow[Hand] > 0.f)
		{
			// (on its way to his back, or lying there; out round his side, never through him)
			const float K = FMath::SmoothStep(0.f, 1.f, StowNow[Hand]);
			const FTransform From = Brand->GetComponentTransform(), To = StowXf(Hand);
			const FVector Mid = FMath::Lerp(From.GetLocation(), To.GetLocation(), K) + Owner->GetActorRightVector() * ((Hand == 0 ? 1.f : -1.f) * 30.f * FMath::Sin(PI * K));
			Brand->SetWorldLocationAndRotation(Mid, FQuat::Slerp(From.GetRotation(), To.GetRotation(), K));
		}
		GripAt[Hand] = Palm;
		OutClock[Hand] = 0.f;
	}
	else
	{
		const FVector Hand0 = C.Pos[0];
		const FVector Dir = (FVector::DownVector * 0.87f + Fwd * 0.5f).GetSafeNormal();
		Brand->SetWorldLocationAndRotation(Hand0, FrameEdge(BrandLong, BrandEdge, Dir, Across(Dir, Fwd, FVector::UpVector)));
		Brand->SetWorldScale3D(FVector(1.f));
	}
	// the warm light rides the blade's middle while it is out
	if (UPointLightComponent* Light = Forge.Lamp[Hand] > 0.f ? nullptr : Lights[Hand].Get())
	{
		// (none: spec v2 11 and 17 allow one 0.08 s light per hit and no glow round a brand; the travel light laid
		// an orange pool on the snow where a lash met the foe at ground height)
		const bool bOn = bVisible && C.bOut && !LGUE3::R9On();
		if (Light->IsVisible() != bOn) Light->SetVisibility(bOn);
		if (bOn)
		{
			Light->SetWorldLocation(Brand->GetComponentLocation() + Brand->GetComponentQuat().RotateVector(BrandLong) * 40.f);
			// (a third, over 1.5 m: the thrown brand's own light lit the foe orange from 4 m)
			Light->SetIntensity(LightCandelas * FMath::Clamp(C.H, 0.f, 1.6f) * (LGUE3::R9On() ? 0.35f : 1.f));
			if (LGUE3::R9On()) Light->SetAttenuationRadius(150.f);
		}
	}
}

float ULGTetherComponent::TrailK() const
{
	return LGUE3::R6On() ? 0.18f : 1.f;
}

void ULGTetherComponent::DrawTrail(int32 Hand, FChain& C, float Dt)
{
	UProceduralMeshComponent* P = Trails[Hand];
	if (!P) return;
	for (FTrailSample& S : C.Trail) S.Age += Dt;
	C.Trail.RemoveAll([this](const FTrailSample& S) { return S.Age > TrailLife; });
	if (C.bOut)
	{
		// the brand's path, and the point TrailWidth back along the chain toward the hand
		const FVector Tip = C.Pos.Last();
		const FVector Toward = (C.Pos[FMath::Max(0, C.Pos.Num() - 4)] - Tip).GetSafeNormal();
		const FVector Inner = Tip + Toward * TrailWidth * TrailK() * (Heat > 1.f ? 1.3f : 1.f);
		if (C.Trail.Num() == 0 || FVector::DistSquared(C.Trail.Last().Tip, Tip) > 9.f)
		{
			float Sweep = 0.f;
			if (C.Trail.Num() > 0)
			{
				const FVector Move = Tip - C.Trail.Last().Tip, Out = (Tip - C.Pos[0]).GetSafeNormal();
				const float Len = static_cast<float>(Move.Size());
				const float Across = static_cast<float>((Move - Out * FVector::DotProduct(Move, Out)).Size());
				Sweep = FMath::SmoothStep(0.35f, 0.75f, Across / FMath::Max(Len, 1e-3f));
			}
			C.Trail.Add(FTrailSample{ Tip, Inner, 0.f, Tip + Toward * FanLength, Sweep });
		}
	}
	if (C.Trail.Num() < 2)
	{
		ClearShape(P);
		if (Embers[Hand] && Embers[Hand]->IsActive()) Embers[Hand]->Deactivate();
		return;
	}
	if (Embers[Hand] && !Embers[Hand]->IsActive()) Embers[Hand]->Activate(true);
	// Catmull-Rom through the samples (3 steps each), so a whip's arc stays round at 30 fps
	TArray<FTrailSample> Smooth;
	const int32 N0 = C.Trail.Num();
	for (int32 I = 0; I + 1 < N0; ++I)
	{
		const FTrailSample& P0 = C.Trail[FMath::Max(0, I - 1)];
		const FTrailSample& P1 = C.Trail[I];
		const FTrailSample& P2 = C.Trail[I + 1];
		const FTrailSample& P3 = C.Trail[FMath::Min(N0 - 1, I + 2)];
		for (int32 K = 0; K < 3; ++K)
		{
			const float T = K / 3.f, T2 = T * T, T3 = T2 * T;
			const auto Cr = [T, T2, T3](const FVector& A, const FVector& B, const FVector& Cc, const FVector& D)
			{
				return 0.5f * ((2.f * B) + (-A + Cc) * T + (2.f * A - 5.f * B + 4.f * Cc - D) * T2 + (-A + 3.f * B - 3.f * Cc + D) * T3);
			};
			Smooth.Add(FTrailSample{ Cr(P0.Tip, P1.Tip, P2.Tip, P3.Tip), Cr(P0.Root, P1.Root, P2.Root, P3.Root), FMath::Lerp(P1.Age, P2.Age, T), Cr(P0.Fan, P1.Fan, P2.Fan, P3.Fan), FMath::Lerp(P1.Sweep, P2.Sweep, T) });
		}
	}
	Smooth.Add(C.Trail.Last());
	// cap the length (newest last): drop what lies beyond TrailMaxLength and taper toward the cut as if it were old
	{
		float Along = 0.f;
		int32 First = 0;
		for (int32 I = Smooth.Num() - 1; I > 0; --I)
		{
			Along += static_cast<float>(FVector::Dist(Smooth[I].Tip, Smooth[I - 1].Tip));
			if (Along > TrailMaxLength) { First = I - 1; break; }
		}
		if (First > 0) Smooth.RemoveAt(0, First);
		Along = 0.f;
		for (int32 I = Smooth.Num() - 1; I >= 0; --I)
		{
			if (I < Smooth.Num() - 1) Along += static_cast<float>(FVector::Dist(Smooth[I].Tip, Smooth[I + 1].Tip));
			Smooth[I].Age = FMath::Max(Smooth[I].Age, TrailLife * FMath::Clamp(Along / TrailMaxLength, 0.f, 1.f));
		}
	}
	// the trail's and fan's colour: magenta (a blade skin's own colour when one is worn), ember during an ember move
	{
		if (!TrailMids[Hand] && TrailMaterial) TrailMids[Hand] = UMaterialInstanceDynamic::Create(TrailMaterial, this);
		if (!FanMids[Hand] && FanMaterial) FanMids[Hand] = UMaterialInstanceDynamic::Create(FanMaterial, this);
		FLinearColor Tint;
		const bool bTint = LGShopRuntime::BladeTint(Tint);
		const int32 Tone = BladeEmberNow() ? 0 : bTint ? 2 : 1;
		if (Tone != TrailTone[Hand] || (Tone == 2 && !Tint.Equals(TrailSkin[Hand])))
		{
			TrailTone[Hand] = Tone;
			TrailSkin[Hand] = Tint;
			const FLinearColor Halo = Tone == 0 ? EmberTrailHalo : Tone == 2 ? Tint : BladeMagenta;
			const FLinearColor Core = Tone == 0 ? EmberTrailCore : Tone == 2 ? (Tint * 0.6f + FLinearColor(0.4f, 0.4f, 0.4f)) : BladeTrailCore;
			if (TrailMids[Hand]) { TrailMids[Hand]->SetVectorParameterValue(TEXT("CoreColor"), Core); TrailMids[Hand]->SetVectorParameterValue(TEXT("HaloColor"), Halo); }
			if (FanMids[Hand]) FanMids[Hand]->SetVectorParameterValue(TEXT("Color"), Tone == 0 ? EmberFan : Halo);
		}
	}
	// the swept fan first (section 1), from the path toward the hand, before the ribbon reshapes the samples
	if (FanMaterial && bFan)
	{
		TArray<FVector> FV, FN;
		TArray<int32> FT;
		TArray<FVector2D> FUV;
		TArray<FLinearColor> FC;
		TArray<FProcMeshTangent> FTan;
		for (int32 I = 0; I < Smooth.Num(); ++I)
		{
			const float Age = FMath::Clamp(Smooth[I].Age / TrailLife, 0.f, 1.f);
			FV.Add(Smooth[I].Tip);
			FV.Add(Smooth[I].Fan);
			FUV.Add(FVector2D(Age, 0.f));
			FUV.Add(FVector2D(Age, 1.f));
			FC.Add(FLinearColor(Heat, 1.f, 1.f, 1.f - Age));
			FC.Add(FLinearColor(Heat, 1.f, 1.f, 1.f - Age));
			FN.Add(FVector::UpVector);
			FN.Add(FVector::UpVector);
			if (I + 1 < Smooth.Num())
			{
				const int32 A = I * 2;
				FT.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
			}
		}
		P->CreateMeshSection_LinearColor(1, FV, FT, FN, FUV, FC, FTan, false);
		P->SetMaterial(1, FanMids[Hand] ? static_cast<UMaterialInterface*>(FanMids[Hand].Get()) : FanMaterial.Get());
	}
	// the ribbon faces the lens: a horizontal whip's own sweep plane is seen edge-on from a shoulder camera (a hairline),
	// so each sample spreads across its path, perpendicular to the view; the core runs down the middle (UV.y = 0.5)
	FVector Eye = GetOwner()->GetActorLocation() - GetOwner()->GetActorForwardVector() * 300.f;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
	// loop 12: the sweep factor smoothed along the trail and the ribbon never flipped from one sample to the next
	// (on a tight curve the view-facing side swapped, and each sample's own alpha: "trail ribbons with red stripe banding")
	{
		TArray<float> Sw;
		for (const FTrailSample& S : Smooth) Sw.Add(S.Sweep);
		for (int32 I = 0; I < Smooth.Num(); ++I)
			Smooth[I].Sweep = 0.25f * Sw[FMath::Max(I - 1, 0)] + 0.5f * Sw[I] + 0.25f * Sw[FMath::Min(I + 1, Sw.Num() - 1)];
	}
	FVector PrevAcross = FVector::ZeroVector;
	for (int32 I = 0; I < Smooth.Num(); ++I)
	{
		const FVector Tan = (Smooth[FMath::Min(I + 1, Smooth.Num() - 1)].Tip - Smooth[FMath::Max(I - 1, 0)].Tip).GetSafeNormal();
		FVector Across = FVector::CrossProduct(Tan, (Eye - Smooth[I].Tip).GetSafeNormal()).GetSafeNormal();
		if (Across.IsNearlyZero()) Across = PrevAcross.IsNearlyZero() ? (Smooth[I].Root - Smooth[I].Tip).GetSafeNormal() : PrevAcross;
		if (!PrevAcross.IsNearlyZero() && FVector::DotProduct(Across, PrevAcross) < 0.f) Across = -Across;
		PrevAcross = Across;
		// tapered: full width at the brand, thinning to nothing along its age (no hard cut at either end)
		const float Age = FMath::Clamp(Smooth[I].Age / TrailLife, 0.f, 1.f);
		const float Half = 0.5f * TrailWidth * TrailK() * (Heat > 1.f ? 1.3f : 1.f) * FMath::Pow(1.f - Age, 0.8f) * FMath::Min(1.f, (I + 1) / 4.f) * Smooth[I].Sweep;
		const FVector Mid = Smooth[I].Tip;
		Smooth[I].Tip = Mid + Across * Half;
		Smooth[I].Root = Mid - Across * Half;
	}
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	const int32 N = Smooth.Num();
	for (int32 I = 0; I < N; ++I)
	{
		const FTrailSample& S = Smooth[I];
		const float Age = FMath::Clamp(S.Age / TrailLife, 0.f, 1.f);
		// UV.x = age, UV.y = 0 on the brand's path .. 1 toward the hand (M_EmberTrail draws the core and the halo);
		// vertex red = heat, alpha = life
		V.Add(S.Tip);
		V.Add(S.Root);
		const FLinearColor VC(Heat, 1.f, 1.f, (1.f - Age) * S.Sweep);
		Col.Add(VC);
		Col.Add(VC);
		UV.Add(FVector2D(Age, 0.f));
		UV.Add(FVector2D(Age, 1.f));
		Nrm.Add(FVector::UpVector);
		Nrm.Add(FVector::UpVector);
		if (I + 1 < N)
		{
			const int32 A = I * 2;
			Tri.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
		}
	}
	P->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, Col, Tan, false);
	if (TrailMaterial) P->SetMaterial(0, TrailMids[Hand] ? static_cast<UMaterialInterface*>(TrailMids[Hand].Get()) : TrailMaterial.Get());
}


void ULGTetherComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	ON_SCOPE_EXIT { if (AfterPlaced) AfterPlaced(); };
	// r4: the hammer's move to his shoulder, placed now that this frame's animation has his hand and chest
	if (ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner())) Hero->PlaceHammerAfterAnim(DeltaTime);
	TickBrandKey();

	for (int32 I = Yanks.Num() - 1; I >= 0; --I)
	{
		FYank& Y = Yanks[I];
		AActor* Who = Y.Who.Get();
		if (!Who) { Yanks.RemoveAt(I); continue; }
		const float K = FMath::Min(1.f, Dt / Y.Left);
		FVector Step = (Y.To - Who->GetActorLocation()) * K;
		Step.Z = 0.f;
		Who->AddActorWorldOffset(Step, true);
		Y.Left -= Dt;
		if (Y.Left <= 0.f) Yanks.RemoveAt(I);
	}

	// v12: the fingers close round the grips while the tethers are carried (ULGAnimInstance's grip, 0.8 by default)
	if (USkeletalMeshComponent* Mesh = Body())
		if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance()))
		{
			const float Want = CVarGrip.GetValueOnGameThread();
			Anim->Grip = bVisible ? (Want >= 0.f ? Want : 1.2f) : 0.8f; // (1.2: the fingers wrap the grip, past the 0.8 resting curl)
			if (const float Sign = CVarGripSign.GetValueOnGameThread(); Sign != 0.f) Anim->GripPalmSign = Sign > 0.f ? 1.f : -1.f;
			Anim->GripFromBind = CVarBladeLook.GetValueOnGameThread() != 0 ? 1.f : 0.f;
			// a carried brand's arm hangs relaxed at the side (the anim instance eases it out under any montage)
			// (out of a fight and free: no move, no guard, no scene's own pose; the idle itself is a montage, so the game's
			// state says when, not the montage slot)
			const ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner());
			const bool bCalm = Hero && Hero->IsFreeToAttack() && !Hero->IsGuarding() && !Hero->IsCinematic() && !(Hero->GetCombo() && Hero->GetCombo()->GetCurrentMove()) && !Hero->IsInCombat(900.f);
			for (int32 H = 0; H < 2; ++H) Anim->bArmsDownWanted[H] = LGUE3::R7On() && !LGUE3::R8On() && bVisible && bCalm && !Chains[H].bOut && !Chains[H].bWind;
			// the hands' own skin folded away under the gloves (ULGAnimInstance keeps the bones as posed for us)
			Anim->bFoldHands = LGUE3::R7On() && GloveParts.Num() > 0;
		}
	// the gloves ride the posed hands whether or not the tethers are out (the father's sword before them)
	if (LGUE3::R6On()) PlaceGloves();
	if (LGUE3::R11On()) PlaceFists();
	if (LGUE3::R11On()) HideStrays();
	if (HandsPlaced) HandsPlaced();
#if !UE_BUILD_SHIPPING
	// QA (-devHandDebug): each hand's grip and how far its middle fingertip stands from the wrist (a fist about
	// 6-8 cm, an open hand 17-19), ten times a second while a brand is out
	static const bool bHandDebug = FParse::Param(LGLaunch::Line(), TEXT("devHandDebug"));
	if (bHandDebug && (HandDebugClock += Dt) > 0.1f)
		if (const USkeletalMeshComponent* Mesh = Body())
			if (const ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance()); Anim && (Chains[0].bOut || Chains[1].bOut))
			{
				HandDebugClock = 0.f;
				FString S;
				for (int32 H = 0; H < 2; ++H)
				{
					const FName Hb = H ? TEXT("hand_l") : TEXT("hand_r"), Tb = H ? TEXT("middle_03_l") : TEXT("middle_03_r");
					FVector Rh, Rt;
					const bool bRec = Anim->HandBoneLocation(Hb, Rh) && Anim->HandBoneLocation(Tb, Rt);
					FVector Ri, Rp;
					const bool bRec2 = Anim->HandBoneLocation(H ? TEXT("index_03_l") : TEXT("index_03_r"), Ri) && Anim->HandBoneLocation(H ? TEXT("pinky_03_l") : TEXT("pinky_03_r"), Rp);
					S += FString::Printf(TEXT(" | %s out %d grip %.2f turn %.2f tip %.1f cm (posed %.1f, index-pinky tips %.1f)"), H ? TEXT("L") : TEXT("R"), Chains[H].bOut, Anim->Grip, Anim->GripAxisWeight[H],
						static_cast<float>(FVector::Dist(Mesh->GetBoneLocation(Hb), Mesh->GetBoneLocation(Tb))), bRec ? static_cast<float>(FVector::Dist(Rh, Rt)) : -1.f, bRec2 ? static_cast<float>(FVector::Dist(Ri, Rp)) : -1.f);
				}
				const ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner());
				const LGCore::MoveSpec* M = Hero && Hero->GetCombo() ? Hero->GetCombo()->GetCurrentMove() : nullptr;
				UE_LOG(LogTemp, Log, TEXT("HandDebug t=%.2f move %s montage %s%s"), GetWorld()->GetTimeSeconds(), M ? UTF8_TO_TCHAR(M->Id.c_str()) : TEXT("-"), Anim->GetCurrentActiveMontage() ? *Anim->GetCurrentActiveMontage()->GetName() : TEXT("-"), *S);
			}
#endif
	if (!bVisible)
	{
		// what flew off the last blow burns out in the air, whoever puts the blades away. It stood still where it was, for as long
		// as they were away: the last blow before Veyr's finisher left a golden star before the gate for ten seconds, and one ember
		// near the lens a flat brown disc
		if (LGUE3::R8On()) TickLeftSparks(Dt);
		// v3: put away (the hammer out, a scene's empty hands), the wrists are the clip's own again. The turn that lays
		// each fist along its brand's handle was left at whatever it held when the chains were hidden, so the hammer in
		// his right hand stayed pointing where the blade had: level and forward through every swing
		if (USkeletalMeshComponent* Mesh = Body())
			if (ULGAnimInstance* Anim = Cast<ULGAnimInstance>(Mesh->GetAnimInstance()))
				for (int32 H = 0; H < 2; ++H)
				{
					// (the hammer resting on his shoulder: his right wrist held on its grip, the knuckles along the haft)
					const ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner());
					FVector RestWrist, RestPommel;
					if (H == 0 && Hero && Hero->HammerRestGrip(RestWrist, RestPommel) && Mesh->GetBoneIndex(TEXT("upperarm_r")) != INDEX_NONE)
					{
						const FTransform& CT = Mesh->GetComponentTransform();
						const FVector Sh = Mesh->GetBoneLocation(TEXT("upperarm_r"));
						// (the elbow: down and out, a little behind the fist)
						const FVector Pole = (Sh + RestWrist) * 0.5f + (Hero->GetActorRightVector() * 0.55f - FVector::UpVector * 0.8f - Hero->GetActorForwardVector() * 0.2f) * 40.f;
						Anim->CarryWristCS[0] = CT.InverseTransformPosition(RestWrist);
						Anim->CarryPoleCS[0] = CT.InverseTransformPosition(Pole);
						Anim->CarryWanted[0] = 1.f;
						Anim->CarryRise[0] = Hero->HammerCarryRise(); // (the hammer's turn to his shoulder lasts as long)
						Anim->CarryFall[0] = 0.08f;
						// (the knuckle line, index to little finger, whichever way it runs along the hand's own Y: the hammer's line)
						// (r4: on its way up the haft turns in his chest's frame: the knuckles follow its line a frame ahead,
						// not the rest's on a clock of their own)
						FVector Line = RestPommel, MovePommel;
						if (Hero->HammerMovePommel(Dt, MovePommel)) Line = MovePommel;
						if (Mesh->GetBoneIndex(TEXT("index_01_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("pinky_01_r")) != INDEX_NONE)
							if (FVector::DotProduct(Mesh->GetBoneLocation(TEXT("pinky_01_r")) - Mesh->GetBoneLocation(TEXT("index_01_r")), Mesh->GetSocketTransform(TEXT("hand_r")).GetUnitAxis(EAxis::Y)) < 0.f) Line = -Line;
						GripTurn[0] = FMath::FInterpTo(GripTurn[0], 1.f, Dt, 12.f);
						Anim->GripAxisCS[0] = CT.InverseTransformVectorNoScale(Line);
						Anim->GripAxisWeight[0] = GripTurn[0];
						Anim->GripTurnMax = 180.f;
						bWristInit[0] = false;
						continue;
					}
					GripTurn[H] = FMath::FInterpTo(GripTurn[H], 0.f, Dt, 14.f);
					Anim->GripAxisWeight[H] = GripTurn[H];
					// (and the carry, which is only updated below: left wanted, it held both wrists at his sides under the
					// finisher's clips and under the hammer's swings: run f8, wrists 45 to 80 cm off the haft)
					Anim->CarryWanted[H] = 0.f;
					Anim->CarryFall[H] = 0.08f;
					bWristInit[H] = false;
				}
		return;
	}
#if !UE_BUILD_SHIPPING
	static const bool bDebug = FParse::Param(LGLaunch::Line(), TEXT("devTetherDebug"));
	if (bDebug && (DebugClock += Dt) > 1.f)
	{
		DebugClock = 0.f;
		if (const USkeletalMeshComponent* Mesh = Body())
		{
			const UAnimInstance* AI = Mesh->GetAnimInstance();
			UE_LOG(LogTemp, Log, TEXT("Tethers body %s anim %s (LG %d) grip %.2f, bones index_01_l %d pinky_01_l %d middle_01_l %d"), Mesh->GetSkeletalMeshAsset() ? *Mesh->GetSkeletalMeshAsset()->GetName() : TEXT("-"), AI ? *AI->GetClass()->GetName() : TEXT("-"),
				Cast<ULGAnimInstance>(AI) != nullptr, Cast<ULGAnimInstance>(AI) ? Cast<ULGAnimInstance>(AI)->Grip : -1.f, Mesh->GetBoneIndex(TEXT("index_01_l")), Mesh->GetBoneIndex(TEXT("pinky_01_l")), Mesh->GetBoneIndex(TEXT("middle_01_l")));
		}
		for (int32 H = 0; H < 2; ++H)
		{
			FVector W, E;
			const bool bArm = Forearm(H, W, E);
			UE_LOG(LogTemp, Log, TEXT("Tethers %d: out %d wind %d heat %.2f turns %.2f arm %d (%.0f cm) brand %s from the wrist, visible %d"), H, Chains[H].bOut, Chains[H].bWind, Chains[H].H, Chains[H].Turns, bArm,
				bArm ? FVector::Dist(W, E) : 0.f, Brands[H] ? *(Brands[H]->GetComponentLocation() - (bArm ? W : HandLocation(H))).ToCompactString() : TEXT("-"), Brands[H] && Brands[H]->IsVisible());
			if (const USkeletalMeshComponent* Mesh = Body())
				if (const ULGAnimInstance* AI = Cast<ULGAnimInstance>(Mesh->GetAnimInstance()))
				{
					const FName Sh = H == 0 ? FName(TEXT("upperarm_r")) : FName(TEXT("upperarm_l"));
					const FVector Rel = Mesh->GetComponentTransform().InverseTransformPosition(W) - Mesh->GetComponentTransform().InverseTransformPosition(HandBone(Mesh, Sh));
					const TCHAR* Sd = H == 0 ? TEXT("r") : TEXT("l");
					const FVector Pi = HandBone(Mesh, FName(*FString::Printf(TEXT("index_01_%s"), Sd))), Pp = HandBone(Mesh, FName(*FString::Printf(TEXT("pinky_01_%s"), Sd)));
					const FVector GA = Mesh->GetComponentTransform().TransformVectorNoScale(AI->GripAxisCS[H]);
					UE_LOG(LogTemp, Log, TEXT("Tethers %d: arms down wanted %d now %.2f, montage %d, wrist from the shoulder (component) %s; knuckle line %s, grip axis %s (%.0f deg apart), brand dir %s"), H, AI->bArmsDownWanted[H], AI->ArmsDownNow[H], AI->IsAnyMontagePlaying(), *Rel.ToCompactString(),
						*(Pp - Pi).GetSafeNormal().ToCompactString(), *GA.ToCompactString(), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct((Pp - Pi).GetSafeNormal(), GA.GetSafeNormal()), -1.f, 1.f))),
						Brands[H] ? *Brands[H]->GetComponentQuat().RotateVector(BrandLong).ToCompactString() : TEXT("-"));
				}
		}
	}
#endif
	const bool bR8 = LGUE3::R8On();
	if (bR8) TickR8(Dt);
	for (int32 H = 0; H < 2; ++H)
	{
		FChain& C = Chains[H];
		C.OutTime = C.bOut ? C.OutTime + Dt : 0.f;
		// a thrown brand sheds small sparks, about 40 a second (bursts of 20 every half second), never flame
		// (its own floating embers instead, ULGTetherComponent::EmitEmbers)
		if (LGUE3::R6On() && !bR8 && C.bOut && HitSparksSystem && Brands[H] && (SparkClock[H] -= Dt) <= 0.f)
		{
			SparkClock[H] = 0.5f;
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, HitSparksSystem, BrandCentre(H), FRotator::ZeroRotator, FVector(0.8f), true, true, ENCPoolMethod::AutoRelease);
		}
		if (!C.bOut) SparkClock[H] = 0.f;
		if (C.HookLeft > 0.f)
		{
			C.HookLeft -= Dt;
			if (const AActor* T = C.HookTarget.Get())
			{
				C.bOut = true;
				C.Head = T->GetActorLocation() + FVector(0, 0, 30.f);
			}
		}
		// (held where the way up holds it; the combo puts it back in his hand every tick before this one)
		if (bHeld[H]) { C.bOut = true; C.Head = HeldAt[H]; }
		StowNow[H] = FMath::FInterpConstantTo(StowNow[H], bStowWanted[H] ? 1.f : 0.f, Dt, 1.f / 0.14f);
		// v12 heat: 0.35 in the hand, 0.7 through a wind-up, 1 out (Ash Fury 1.6), quick to flare and slower to cool
		// (spec v2 6.2: spins and Ash Fury at 1.2, more burns white)
		const float Fury = Heat > 1.f ? (bR8 ? 1.2f : Heat) : 1.f;
		const float OutHeat = bR8 ? (bSpin[H] || Heat > 1.f ? 1.2f : 1.f) : Heat;
		const float Want = C.bOut ? OutHeat : (C.bWind ? HeatWindup : HeatCarried) * (bR8 ? 1.f : Fury);
		C.H = Forge.bGlows ? Forge.Heat : FMath::FInterpTo(C.H, Want, Dt, Want > C.H ? 14.f : 4.f);
		if (EdgeMids[H]) EdgeMids[H]->SetScalarParameterValue(TEXT("Heat"), C.H);
		if (VentMids[H]) VentMids[H]->SetScalarParameterValue(TEXT("Heat"), C.H);
		ApplyLook(H);
		// the coil pays out from 3.5 to 1.5 turns over 0.08 s as the brand leaves, and winds back over 0.12 s on the catch
		C.Turns = FMath::FInterpConstantTo(C.Turns, C.bOut ? CoilTurnsOut : CoilTurns, Dt, (CoilTurns - CoilTurnsOut) / (C.bOut ? 0.08f : 0.12f));
		const FVector Hand = HandLocation(H);
		if (C.Pos.Num() != Nodes) { C.Pos.Init(Hand, Nodes); C.Prev = C.Pos; }
		StepChain(C, Hand, Dt);
		DrawChain(H, C, Hand);
		if (bR8) DrawTipStreak(H, C, Dt);
		else DrawTrail(H, C, Dt);
		if (bR8) { UpdateCarry(H, Dt); EmitEmbers(H, Dt); }
		TickFlames(H, Dt);
	}
	if (bR8)
	{
		TickLeftSparks(Dt);
		if (bMask) for (int32 H = 0; H < 2; ++H) if (EdgeClones[H] && Brands[H]) EdgeClones[H]->SetWorldTransform(Brands[H]->GetComponentTransform());
	}
}

// ---------------------------------------------------------------- (blade spec v2)
void ULGTetherComponent::TickR8(float Dt)
{
	const ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner());
	// the move's path per hand (thrusts turn their brands 32 degrees, spins burn at 1.2 and shed 45 embers a second)
	for (int32 H = 0; H < 2; ++H) { bThrust[H] = bSpin[H] = false; KindNow[H] = 0; }
	if (const LGCore::MoveSpec* M = Hero && Hero->GetCombo() ? Hero->GetCombo()->GetCurrentMove() : nullptr)
		for (const LGCore::HeadSpec& P : M->Heads)
		{
			const int32 H = P.Hand == LGCore::EHand::Left ? 1 : 0;
			KindNow[H] = static_cast<int32>(P.Kind);
			bThrust[H] = P.Kind == LGCore::EPathKind::Thrust;
			bSpin[H] = P.Kind == LGCore::EPathKind::Spin || P.Kind == LGCore::EPathKind::SpinRise;
		}
	if (GloveMid)
	{
		const float Wm = CVarR8GloveWarm.GetValueOnGameThread();
		FLinearColor Gc = Lin(0x33, 0x26, 0x1D) * CVarR8Glove.GetValueOnGameThread();
		Gc.R *= 1.f + 0.5f * Wm; Gc.G *= 1.f - 0.05f * Wm; Gc.B *= 1.f - 0.55f * Wm;
		GloveMid->SetVectorParameterValue(TEXT("Color"), Gc);
		GloveMid->SetScalarParameterValue(TEXT("Specular"), 0.3f - 0.15f * Wm);
	}
	if (!GloveLeatherMid)
		if (UMaterialInterface* Leather = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/V02/Arin/MI_Arin_Leather.MI_Arin_Leather"), nullptr, LOAD_NoWarn | LOAD_Quiet))
			GloveLeatherMid = UMaterialInstanceDynamic::Create(Leather, this);
	if (GloveLeatherMid)
	{
		GloveLeatherMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.20f, 0.13f, 0.09f) * CVarR8Glove.GetValueOnGameThread());
		GloveLeatherMid->SetScalarParameterValue(TEXT("RoughnessScale"), 1.0f);
	}
	if (const int32 Want = CVarR8GloveMat.GetValueOnGameThread(); Want != GloveMatNow)
	{
		GloveMatNow = Want;
		UMaterialInterface* M = Want == 1 && GloveLeatherMid ? GloveLeatherMid.Get() : GloveMid.Get();
		if (M)
		{
			for (UStaticMeshComponent* G : GloveParts) if (G) G->SetMaterial(0, M);
			for (int32 H = 0; H < 2; ++H) if (Wraps[H] && !CoilMesh) Wraps[H]->SetMaterial(0, M);
			for (int32 H = 0; H < 2; ++H) if (Fists[H]) Fists[H]->SetMaterial(0, M);
		}
		// (lit like the brands: the world's lights and the people's key light both)
		if (const USkeletalMeshComponent* Bd = Body())
			for (UStaticMeshComponent* G : GloveParts)
				if (G) { G->SetLightingChannels(true, Bd->LightingChannels.bChannel1, Bd->LightingChannels.bChannel2); G->bAffectDistanceFieldLighting = false; }
		if (const USkeletalMeshComponent* Bd = Body())
			for (int32 H = 0; H < 2; ++H)
				if (Fists[H]) Fists[H]->SetLightingChannels(true, Bd->LightingChannels.bChannel1, Bd->LightingChannels.bChannel2);
		// (and the forearm wraps, which kept the channels the body had when they were made and drew black
		// on the forearm, unlit: placed at last, the wrap under the coil read as a black sleeve)
		if (LGUE3::R11On())
			if (const USkeletalMeshComponent* Bd = Body())
				for (int32 H = 0; H < 2; ++H)
					if (Wraps[H]) { Wraps[H]->SetLightingChannels(true, Bd->LightingChannels.bChannel1, Bd->LightingChannels.bChannel2); Wraps[H]->bAffectDistanceFieldLighting = false; }
		UE_LOG(LogTemp, Log, TEXT("Tethers r8: gloves on %s, body channels %d%d%d, glove casts %d"), M ? *M->GetName() : TEXT("-"), Body() ? Body()->LightingChannels.bChannel0 : -1, Body() ? Body()->LightingChannels.bChannel1 : -1, Body() ? Body()->LightingChannels.bChannel2 : -1, GloveParts.Num() && GloveParts[0] ? GloveParts[0]->CastShadow : -1);
	}
	// the guard's "Brands High": raised over 0.10 s, lowered over 0.16 s
	const bool bGuard = Hero && Hero->IsGuarding() && bVisible && !bClipHands;
	GuardW = FMath::FInterpConstantTo(GuardW, bGuard ? 1.f : 0.f, Dt, bGuard ? 10.f : 1.f / 0.16f);
}

void ULGTetherComponent::TickLeftSparks(float Dt)
{
	// the hit lights burn 0.08 s
	for (int32 K = 0; K < HitLights.Num(); ++K)
		if (HitLightLeft[K] > 0.f && (HitLightLeft[K] -= Dt) <= 0.f && HitLights[K]) HitLights[K]->SetVisibility(false);
	StepSparks(Dt);
	DrawSparks();
}

void ULGTetherComponent::UpdateCarry(int32 Hand, float Dt)
{
	ALGCharacter* Hero = Cast<ALGCharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Body();
	ULGAnimInstance* Anim = Mesh ? Cast<ULGAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!Hero || !Anim) return;
	// v3: the Warden's finisher holds his wrists on the haft itself (LGHammerV3Runtime.cpp FinisherHandsV3)
	// (and lets go of them: a carry still wanted from the moment before held both wrists at his sides through every clip)
	if (Hero->IsFinisherScene())
	{
		Anim->CarryWanted[Hand] = 0.f;
		Anim->CarryFall[Hand] = 0.08f;
		bWristInit[Hand] = false;
		return;
	}
	const FChain& C = Chains[Hand];
	const bool bFree = Forge.bCarry || (Hero->IsFreeToAttack() && !Hero->IsCinematic() && !(Hero->GetCombo() && Hero->GetCombo()->GetCurrentMove()));
	const bool bGuard = Hero->IsGuarding() && !bClipHands;
	const bool bCarry = bVisible && !bClipHands && !C.bOut && !C.bWind && (bGuard || bFree) && Hero->HasTethers();
	FVector O, F, R;
	FVector Wrist, Elbow;
	// (spec v2 12.2): in the Ember Cyclone both arms stand out to the sides, 20 degrees under the shoulder, the
	// fist toward its own brand, so each chain leaves its fist level (the clip's left hand hung open at the hip
	// and its chain dropped straight down from it)
	if (LGUE3::R10On() && bVisible && C.bOut && bSpin[Hand] && Hero->HasTethers() && HeroFrame(O, F, R) && Forearm(Hand, Wrist, Elbow))
	{
		const FName ShB = Hand == 0 ? FName(TEXT("upperarm_r")) : FName(TEXT("upperarm_l"));
		const FVector Sh = Mesh->GetBoneIndex(ShB) != INDEX_NONE ? Mesh->GetBoneLocation(ShB) : Elbow;
		const float Reach = static_cast<float>(FVector::Dist(Sh, Elbow) + FVector::Dist(Elbow, Wrist)) * 0.93f;
		const FVector Out = R * (Hand == 0 ? 1.f : -1.f);
		// (toward the brand in the ground plane, kept on this arm's side: never across the chest)
		FVector To = (C.Pos.Num() ? C.Pos.Last() : Sh + Out * 100.f) - Sh;
		To.Z = 0.f;
		To = To.GetSafeNormal();
		if (FVector::DotProduct(To, Out) < 0.35f) To = (To - Out * (FVector::DotProduct(To, Out) - 0.35f)).GetSafeNormal();
		const FVector Dir = (To * FMath::Cos(FMath::DegreesToRadians(20.f)) - FVector::UpVector * FMath::Sin(FMath::DegreesToRadians(20.f))).GetSafeNormal();
		const FVector WT = Sh + Dir * Reach;
		const FVector Pole = Sh + Dir * (0.5f * Reach) - FVector::UpVector * 30.f - F * 10.f;
		const FTransform& CT = Mesh->GetComponentTransform();
		Anim->CarryWristCS[Hand] = CT.InverseTransformPosition(WT);
		Anim->CarryPoleCS[Hand] = CT.InverseTransformPosition(Pole);
		Anim->CarryWanted[Hand] = 1.f;
		Anim->CarryRise[Hand] = 0.08f;
		Anim->CarryFall[Hand] = 0.12f;
		Anim->GripTurnMax = 180.f;
		bWristInit[Hand] = false;
		return;
	}
	if (!bCarry || !HeroFrame(O, F, R) || !Forearm(Hand, Wrist, Elbow))
	{
		Anim->CarryWanted[Hand] = 0.f;
		Anim->CarryFall[Hand] = 0.08f;
		Anim->GripTurnMax = 180.f;
		bWristInit[Hand] = false;
		Anim->bNoCrouch = false;
		return;
	}
	const float Hh = HeroH;
	const FVector Out = R * (Hand == 0 ? 1.f : -1.f), Up = FVector::UpVector;
	// spec v2 3.1 (carried): the grip centre 0.60 H up, 0.12 H out, 0.10 H forward; 4.1 (guard): 0.86 H up, 0.085 H out,
	// 0.16 H forward, the elbow 0.70 H up and 0.14 H out
	const FVector Carried = O + Up * (0.60f * Hh) + Out * (0.12f * Hh) + F * (0.10f * Hh);
	const FVector Guarded = O + Up * (0.86f * Hh) + Out * (0.085f * Hh) + F * (0.16f * Hh);
	const float Gw = FMath::Clamp(GuardW, 0.f, 1.f);
	const FVector G = FMath::Lerp(Carried, Guarded, Gw);
	const FTransform Actor = Hero->GetActorTransform();
	// the wrist target is walked onto the place that puts the drawn grip centre (the fist's middle) on G
	// (while a clip still has a part of his arms the way left is measured anew each time, not added up)
	if (!bWristInit[Hand] || GripAt[Hand].IsZero() || Forge.bCarry)
	{
		WristTargetLocal[Hand] = Actor.InverseTransformPosition(Wrist + (G - (GripAt[Hand].IsZero() ? Wrist : GripAt[Hand])));
		bWristInit[Hand] = true;
	}
	else WristTargetLocal[Hand] += Actor.InverseTransformVector(G - GripAt[Hand]) * 0.5f;
	// (never further from the shoulder than the arm reaches)
	const FName ShB = Hand == 0 ? FName(TEXT("upperarm_r")) : FName(TEXT("upperarm_l"));
	const FVector Sh = Mesh->GetBoneIndex(ShB) != INDEX_NONE ? Mesh->GetBoneLocation(ShB) : Elbow;
	const float Reach = static_cast<float>(FVector::Dist(Sh, Elbow) + FVector::Dist(Elbow, Wrist)) * 0.985f;
	FVector WT = Actor.TransformPosition(WristTargetLocal[Hand]);
	if (FVector::Dist(WT, Sh) > Reach) { WT = Sh + (WT - Sh).GetSafeNormal() * Reach; WristTargetLocal[Hand] = Actor.InverseTransformPosition(WT); }
	// the elbow: back and out 30 degrees carried; below and outside the fist in the guard
	const FVector PoleCarry = (Sh + G) * 0.5f + (-F * 0.866f + Out * 0.5f) * 40.f;
	const FVector PoleGuard = O + Up * (0.70f * Hh) + Out * (0.14f * Hh) + F * (0.05f * Hh) - Up * 20.f;
	const FVector Pole = FMath::Lerp(PoleCarry, PoleGuard, Gw);
	const FTransform& CT = Mesh->GetComponentTransform();
	Anim->CarryWristCS[Hand] = CT.InverseTransformPosition(WT);
	Anim->CarryPoleCS[Hand] = CT.InverseTransformPosition(Pole);
	// (walking: the clip's arm swing on top, a quarter of it)
	const float Moving = FMath::Clamp(static_cast<float>(Hero->GetVelocity().Size2D()) / 300.f, 0.f, 1.f);
	Anim->CarryWanted[Hand] = bGuard ? 1.f : 1.f - 0.25f * Moving;
	Anim->CarryRise[Hand] = bGuard ? 0.1f : 0.25f;
	Anim->CarryFall[Hand] = bGuard ? 0.16f : 0.12f;
	Anim->GripTurnMax = 180.f;
	Anim->bNoCrouch = bGuard;
}

// small torn tongues along the brand, their feet on it, their tips drawn out behind its swing. Lit once and used again; put out
// they are hidden and cost nothing
void ULGTetherComponent::TickFlames(int32 Hand, float Dt)
{
	UStaticMeshComponent* Brand = Brands[Hand];
	if (!Brand) return;
	const bool bWant = bAblaze && bVisible && !bMask && Brand->IsVisible() && LGFlames::On();
	if (bWant && !Flames[Hand])
	{
		const float Long = static_cast<float>(FVector::Dist(Brand->GetComponentLocation(), BrandTip(Hand))) / 100.f;
		Flames[Hand] = LGFlames::Light(GetOwner(), Brand, NAME_None, Brand->GetComponentLocation(), 0.f, LGCore::Flames::Blade(FMath::Clamp(Long, 0.3f, 1.2f), LGFlames::Low(), 11 + Hand), 1.f, -1.f, 0.2f);
		if (UProceduralMeshComponent* F = Flames[Hand])
		{
			F->SetUsingAbsoluteRotation(false);
			F->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotationMatrix::MakeFromX(BrandLong).Rotator());
			F->SetBoundsScale(1.6f); // (the tongues stand upright whichever way the brand points)
			bFlaming[Hand] = true;
		}
		FlameWas[Hand] = BrandTip(Hand);
		return;
	}
	UProceduralMeshComponent* F = Flames[Hand];
	if (!F) return;
	if (bWant != bFlaming[Hand])
	{
		bFlaming[Hand] = bWant;
		if (bWant) { F->SetVisibility(true); LGFlames::Again(F, 600.f, 0.2f); FlameWas[Hand] = BrandTip(Hand); }
		else { LGFlames::Burn(F, 0.f, 0.2f); FlameOut[Hand] = 0.3f; }
	}
	if (!bWant)
	{
		if (FlameOut[Hand] > 0.f && ((FlameOut[Hand] -= Dt) <= 0.f || !bVisible)) { FlameOut[Hand] = 0.f; F->SetVisibility(false); }
		return;
	}
	if (Dt <= 0.f) return;
	const FVector Tip = BrandTip(Hand), Speed = (Tip - FlameWas[Hand]) / Dt;
	FlameWas[Hand] = Tip;
	// (as long again behind it at 9 m/s, at most twice; it hangs after for a moment)
	FlameLean[Hand] = FMath::Lerp(FlameLean[Hand], (-Speed / 900.f).GetClampedToMaxSize(2.0), FMath::Min(1.f, Dt * 14.f));
	LGFlames::Lean(F, FlameLean[Hand]);
}

void ULGTetherComponent::EmitEmbers(int32 Hand, float Dt)
{
	// spec v2 6.5: none carried or winding up; 30 a second per brand out or swinging, 45 in spins and Ash Fury; born on the
	// tip half, 0.3-0.5 s, 1.0-2.5 m/s back along the brand's path and 0.3 m/s up, falling at 2 m/s2, 1.5-2.5 cm round
	FChain& C = Chains[Hand];
	if (!C.bOut || C.Rein.Num() > 1 || !Brands[Hand] || !bVisible) { EmberClock[Hand] = 0.f; return; }
	const float Rate = bSpin[Hand] || Heat > 1.f ? 45.f : 30.f;
	EmberClock[Hand] += Dt * Rate;
	const FVector Centre = BrandCentre(Hand), Tip = BrandTip(Hand);
	const FVector Back = C.HeadVel.SizeSquared() > 1.f ? -C.HeadVel.GetSafeNormal() : -Brands[Hand]->GetComponentQuat().RotateVector(BrandLong);
	while (EmberClock[Hand] >= 1.f)
	{
		EmberClock[Hand] -= 1.f;
		FSpark E;
		E.P = FMath::Lerp(Centre, Tip, FMath::FRand());
		E.V = (Back * FMath::FRandRange(100.f, 250.f) + FMath::VRand() * 25.f) + FVector(0.f, 0.f, 30.f);
		E.Life = FMath::FRandRange(0.3f, 0.5f);
		E.bStreak = false;
		E.Size = FMath::FRandRange(1.5f, 2.5f);
		E.Gravity = 200.f;
		Sparks.Add(E);
	}
}

void ULGTetherComponent::StepSparks(float Dt)
{
	for (int32 I = Sparks.Num() - 1; I >= 0; --I)
	{
		FSpark& S = Sparks[I];
		S.Age += Dt;
		if (S.Age >= S.Life) { Sparks.RemoveAtSwap(I); continue; }
		S.V.Z -= S.Gravity * Dt;
		S.P += S.V * Dt;
	}
	if (Sparks.Num() > 600) Sparks.RemoveAt(0, Sparks.Num() - 600);
}

void ULGTetherComponent::DrawSparks()
{
	if (!SparkMesh) return;
	if (Sparks.Num() == 0) { ClearShape(SparkMesh); return; }
	FVector Eye = GetOwner()->GetActorLocation() - GetOwner()->GetActorForwardVector() * 300.f;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
	TArray<FVector> V, N;
	TArray<int32> T;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	// colour over life: #FFD68A at birth, #FF7A1E at half, #B0300A at death, fading out
	static const FLinearColor Own[3] = { FLinearColor(FColor(0xFF, 0xD6, 0x8A)), FLinearColor(FColor(0xFF, 0x7A, 0x1E)), FLinearColor(FColor(0xB0, 0x30, 0x0A)) };
	// (a bought blade's sparks in its own hue, but in an ember move)
	const bool bHue = bSkin && !BladeEmberNow();
	const FLinearColor Hue = SkinHue(), C0 = bHue ? FMath::Lerp(Hue, FLinearColor::White, 0.25f) : Own[0], C1 = bHue ? Hue : Own[1], C2 = bHue ? Hue * 0.45f : Own[2];
	for (const FSpark& S : Sparks)
	{
		const float F = FMath::Clamp(S.Age / S.Life, 0.f, 1.f);
		FLinearColor Cc = F < 0.5f ? FMath::Lerp(C0, C1, F / 0.5f) : FMath::Lerp(C1, C2, (F - 0.5f) / 0.5f);
		Cc.A = 1.f - FMath::SmoothStep(0.65f, 1.f, F);
		const FVector ToEye = (Eye - S.P).GetSafeNormal();
		const int32 B = V.Num();
		if (S.bStreak)
		{
			// a velocity-stretched streak: 2.5 cm wide, speed x 0.025 s long, its head at the spark
			const float Speed = static_cast<float>(S.V.Size());
			const FVector Dir = Speed > 1.f ? S.V / Speed : FVector::UpVector;
			const FVector Tail = S.P - Dir * Speed * 0.025f;
			FVector Side = FVector::CrossProduct(Dir, ToEye).GetSafeNormal();
			if (Side.IsNearlyZero()) Side = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal();
			Side *= S.Size * 0.5f;
			V.Append({ S.P + Side, S.P - Side, Tail + Side, Tail - Side });
			for (int32 K = 0; K < 4; ++K) UV.Add(FVector2D(0.5f, 0.5f));
		}
		else
		{
			const FVector Right = FVector::CrossProduct(ToEye, FVector::UpVector).GetSafeNormal() * S.Size * 0.5f;
			const FVector Upv = FVector::CrossProduct(Right.GetSafeNormal(), ToEye).GetSafeNormal() * S.Size * 0.5f;
			V.Append({ S.P - Right + Upv, S.P + Right + Upv, S.P - Right - Upv, S.P + Right - Upv });
			UV.Append({ FVector2D(0.f, 0.f), FVector2D(1.f, 0.f), FVector2D(0.f, 1.f), FVector2D(1.f, 1.f) });
		}
		for (int32 K = 0; K < 4; ++K) { Col.Add(Cc); N.Add(ToEye); }
		T.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
	}
	SparkMesh->CreateMeshSection_LinearColor(0, V, T, N, UV, Col, Tan, false);
	if (bMask && MaskSolid) SparkMesh->SetMaterial(0, MaskSolid);
	else if (SparkMid)
	{
		SparkMid->SetScalarParameterValue(TEXT("Gain"), LGUE3::R10On() ? CVarR10Spark.GetValueOnGameThread() : CVarR8Spark.GetValueOnGameThread());
		SparkMesh->SetMaterial(0, SparkMid);
	}
}

void ULGTetherComponent::DrawTipStreak(int32 Hand, FChain& C, float Dt)
{
	// spec v2 10.5: a short camera-facing streak from the brand's tip only: 5 cm wide at the tip tapering to nothing, 0.12 s
	// long, at most 0.8 m, #FFC070 fading out, only where the tip crosses the view at 4 m/s or more
	UProceduralMeshComponent* P = Trails[Hand];
	if (!P) return;
	if (Embers[Hand] && Embers[Hand]->IsActive()) Embers[Hand]->Deactivate();
	TArray<FTip>& Ts = Tips[Hand];
	for (FTip& T : Ts) T.Age += Dt;
	Ts.RemoveAll([](const FTip& T) { return T.Age > 0.12f; });
	FVector Eye = GetOwner()->GetActorLocation() - GetOwner()->GetActorForwardVector() * 300.f;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
	if (C.bOut && C.Rein.Num() < 2 && Brands[Hand]) // (a blade that lies still on something pulls no streak)
	{
		const FVector Tip = BrandTip(Hand);
		float Across = 0.f;
		if (!LastTip[Hand].IsZero() && Dt > 0.f)
		{
			const FVector Vel = (Tip - LastTip[Hand]) / Dt;
			const FVector View = (Tip - Eye).GetSafeNormal();
			Across = static_cast<float>((Vel - View * FVector::DotProduct(Vel, View)).Size());
		}
		Ts.Add(FTip{ Tip, 0.f, Across });
		LastTip[Hand] = Tip;
	}
	else { Ts.Reset(); LastTip[Hand] = FVector::ZeroVector; }
	// newest last; cap the length at 0.8 m
	float Len = 0.f;
	int32 First = 0;
	for (int32 I = Ts.Num() - 1; I > 0; --I)
	{
		Len += static_cast<float>(FVector::Dist(Ts[I].P, Ts[I - 1].P));
		if (Len > 80.f) { First = I; break; }
	}
	if (Ts.Num() - First < 2 || !SparkMid) { ClearShape(P); return; }
	TArray<FVector> V, N;
	TArray<int32> Tri;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	// (a deeper orange at two thirds the strength: round 9's #FFC070 burned to a white fan at the tip)
	const bool bR10Tip = LGUE3::R10On();
	const FLinearColor Core = bSkin && !BladeEmberNow() ? SkinHue() : bR10Tip ? FLinearColor(FColor(0xFF, 0x8C, 0x38)) : FLinearColor(FColor(0xFF, 0xC0, 0x70));
	const int32 Cnt = Ts.Num() - First;
	for (int32 I = First; I < Ts.Num(); ++I)
	{
		const int32 J = I - First;
		const FVector Tg = (Ts[FMath::Min(I + 1, Ts.Num() - 1)].P - Ts[FMath::Max(I - 1, First)].P).GetSafeNormal();
		FVector Side = FVector::CrossProduct(Tg, (Eye - Ts[I].P).GetSafeNormal()).GetSafeNormal();
		const float K = static_cast<float>(J) / FMath::Max(1, Cnt - 1); // 0 oldest .. 1 at the tip
		const float Half = 2.5f * K;
		FLinearColor Cc = Core;
		Cc.A = K * FMath::SmoothStep(400.f, 600.f, Ts[I].Across) * (bR10Tip ? 0.65f : 1.f);
		V.Append({ Ts[I].P + Side * Half, Ts[I].P - Side * Half });
		UV.Append({ FVector2D(0.5f, 0.5f), FVector2D(0.5f, 0.5f) });
		Col.Append({ Cc, Cc });
		N.Append({ FVector::UpVector, FVector::UpVector });
		if (J + 1 < Cnt) Tri.Append({ J * 2, J * 2 + 2, J * 2 + 1, J * 2 + 1, J * 2 + 2, J * 2 + 3 });
	}
	P->CreateMeshSection_LinearColor(0, V, Tri, N, UV, Col, Tan, false);
	P->SetMaterial(0, SparkMid);
}

void ULGTetherComponent::TickBrandKey()
{
	if (!BrandKey) return;
	// the view the player sees: the play lens, a cutscene's camera, the guard's framed POV, the shots bot's close camera
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FQuat View = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
	// the people's key, fill and rim (ALGCharacter::BeginPlay: on his play camera; the area's look sets their strength and
	// colour) copied onto the brands' own lights and turned against the view actually seen: from the play lens the brands
	// are lit as round 10 lit them, from any other lens the key stays a key and the rim a rim
	const UDirectionalLightComponent *Key = nullptr, *Fill = nullptr, *Rim = nullptr;
	TInlineComponentArray<UDirectionalLightComponent*> DirLights(GetOwner());
	for (const UDirectionalLightComponent* L : DirLights)
	{
		if (!L) continue;
		if (L->GetFName() == TEXT("KeyLight")) Key = L;
		else if (L->GetFName() == TEXT("FillLight")) Fill = L;
		else if (L->GetFName() == TEXT("RimLight")) Rim = L;
	}
	auto Mirror = [&](UDirectionalLightComponent* To, const UDirectionalLightComponent* From, const FRotator& Fallback, float Scale, float Floor)
	{
		if (!To) return;
		To->SetWorldRotation((View * (From ? From->GetRelativeRotation() : Fallback).Quaternion()).Rotator());
		const float I = FMath::Max(From ? From->Intensity * Scale : 0.f, Floor);
		if (!FMath::IsNearlyEqual(To->Intensity, I)) To->SetIntensity(I);
		if (From && To->GetLightColor() != From->GetLightColor()) To->SetLightColor(From->GetLightColor());
	};
	const float Ks = CVarR11BrandKey.GetValueOnGameThread();
	Mirror(BrandKey, Key, FRotator(-35.f, -40.f, 0.f), Ks, CVarR11KeyMin.GetValueOnGameThread());
	Mirror(BrandFill, Fill, FRotator(-12.f, 0.f, 0.f), Ks, 0.f);
	Mirror(BrandRim, Rim, FRotator(-28.f, 180.f, 0.f), CVarR11BrandRim.GetValueOnGameThread(), 0.f);
}

void ULGTetherComponent::HideStrays()
{
	// a guard on the parts worn on Arin's hands and forearms (the gloves, the fists, the wraps and the
	// iron cuffs): one that stands outside his body's own bounds by more than 1 m, or at the world origin while he does
	// not, was never placed this frame (round 11's wraps stood at the origin for whole chapters), so it is hidden, never
	// drawn there (his body's bounds, not his capsule: a knock-down throws the body a metre or two off the capsule)
	const AActor* Owner = GetOwner();
	const USkeletalMeshComponent* Mesh = Body();
	if (!Owner || !Mesh) return;
	const FVector At = Mesh->Bounds.Origin;
	const float Reach = static_cast<float>(Mesh->Bounds.SphereRadius) + 100.f;
	const bool bOwnerAtOrigin = At.SizeSquared() < 300.f * 300.f;
	auto Check = [&](UPrimitiveComponent* P)
	{
		if (!P || !P->IsVisible()) return;
		const FVector L = P->GetComponentLocation();
		if (FVector::DistSquared(L, At) < Reach * Reach && (bOwnerAtOrigin || L.SizeSquared() > 1.f)) return;
		P->SetVisibility(false);
#if !UE_BUILD_SHIPPING
		if (!StrayLogged.Contains(P->GetFName()))
		{
			StrayLogged.Add(P->GetFName());
			UE_LOG(LogTemp, Warning, TEXT("Tethers: %s hidden: at %s, %.0f cm from the body's middle, its reach %.0f (never placed)"), *P->GetName(), *L.ToCompactString(), static_cast<float>(FVector::Dist(L, At)), Reach);
		}
#endif
	};
	for (int32 H = 0; H < 2; ++H)
	{
		Check(Wraps[H]);
		Check(Fists[H]);
		Check(Cuffs[H]);
	}
	for (UStaticMeshComponent* G : GloveParts) Check(G);
#if !UE_BUILD_SHIPPING
	// QA (lg.R11FistLog 1): the wraps' state twice a second (DescribeForQA's wrap line)
	if (CVarR11FistLog.GetValueOnGameThread() != 0 && GetWorld() && GetWorld()->GetTimeSeconds() - WrapLogAt > 0.5)
	{
		WrapLogAt = GetWorld()->GetTimeSeconds();
		UE_LOG(LogTemp, Log, TEXT("Tethers r11 wraps: %s"), *DescribeForQA());
	}
#endif
}

void ULGTetherComponent::PlaceFists()
{
	// SM_GloveFistR11 is authored in a hand frame (Scripts/blender_r11_parts.py): X wrist -> knuckles (the knuckle line at
	// 8.8 cm), Z the palm side, index -> little finger along -Y; its grip's axis runs along Y through (9.8, 0, 2.2), where
	// PlaceBrand puts the carried brand's grip (1 cm past the knuckles, 2.2 cm in toward the palm)
	USkeletalMeshComponent* Mesh = Body();
	if (!Mesh) return;
	const bool bShow = Mesh->IsVisible() && !GetOwner()->IsHidden();
	for (int32 H = 0; H < 2; ++H)
	{
		UStaticMeshComponent* F = Fists[H];
		if (!F || !F->IsVisible()) continue;
		const TCHAR* Sd = H == 0 ? TEXT("r") : TEXT("l");
		auto B = [&](const TCHAR* Name) { return FName(*FString::Printf(TEXT("%s_%s"), Name, Sd)); };
		const FVector Wrist = HandBone(Mesh, B(TEXT("hand")));
		const FVector Pi = HandBone(Mesh, B(TEXT("index_01"))), Pp = HandBone(Mesh, B(TEXT("pinky_01"))), Kn = (Pi + Pp) * 0.5f;
		const float KnD = static_cast<float>(FVector::Dist(Kn, Wrist));
		if (KnD < 2.f) { F->SetVisibility(false); continue; }
		const FVector X = (Kn - Wrist) / KnD;
		FVector Palm = FVector::CrossProduct(Kn - Wrist, Pp - Pi).GetSafeNormal();
		if (FVector::DotProduct(Palm, HandBone(Mesh, B(TEXT("thumb_01"))) - (Wrist + Kn) * 0.5f) < 0.f) Palm = -Palm;
		FMatrix M = FRotationMatrix::MakeFromXZ(X, Palm);
		// (the mesh's -Y runs index -> little finger: a hand whose frame runs the other way is drawn mirrored)
		const float Mirror = FVector::DotProduct(M.GetScaledAxis(EAxis::Y), Pp - Pi) > 0.f ? -1.f : 1.f;
		const float Sc = KnD / 8.8f * CVarR11FistScale.GetValueOnGameThread();
		FVector At = Wrist;
		// the carried brand's grip through the fist's grip: the fist slides (at most 2.5 cm) across its own axis to it
		const FQuat Q = M.ToQuat();
		if (bVisible && !Chains[H].bOut && !GripAt[H].IsZero())
		{
			const FVector GripLocal = Q.UnrotateVector(GripAt[H] - Wrist) / Sc;
			FVector Shift(GripLocal.X - 9.8f, 0.f, GripLocal.Z - 2.2f);
			Shift = Shift.GetClampedToMaxSize(2.5f);
			At += Q.RotateVector(Shift) * Sc;
			if (CVarR11FistLog.GetValueOnGameThread() != 0)
			{
				const FVector BrandAxis = Brands[H] ? Brands[H]->GetComponentQuat().RotateVector(BrandLong) : FVector::ZeroVector;
				UE_LOG(LogTemp, Log, TEXT("Tethers r11 fist %d: knuckles %.1f cm, scale %.2f, mirror %.0f, grip local (%.1f, %.1f, %.1f), grip axis . Y %.2f"), H, KnD, Sc, Mirror, GripLocal.X, GripLocal.Y, GripLocal.Z, FMath::Abs(FVector::DotProduct(BrandAxis, Q.GetAxisY())));
			}
		}
		F->SetWorldLocationAndRotation(At, Q);
		F->SetWorldScale3D(FVector(Sc, Sc * Mirror, Sc));
		F->SetVisibility(bShow);
	}
}
