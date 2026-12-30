// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCameraGuard.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCameraRig.h"
#include "LGCore/LGViewAfter.h"
#include "LGCore/LGFreeLook.h"
#include "LGCore/LGPhone.h"
#include "LGCore/LGPropRules.h"
#include "LGCore/LGStage.h"
#include "LGCore/LGTwoShot.h"
#include "LGCore/LGLensNear.h"
#include "LGCore/LGCamSteady.h"
#include "LGCore/LGSceneLens.h"
#include "LGStoryTour.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LGSolid.h"
#include "LastGod.h"
#include "LGChapter.h"
#include "LGLivingFireRuntime.h"
#include "LGCharacter.h"
#include "LGEnemy.h"
#include "LGBossLook.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHeadAnimInstance.h"
#include "LGPlayBounds.h"
#include "LGTetherComponent.h"
#include "LGTutorial.h"

#include "Animation/SkeletalMeshActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "LGTypes.h"
#include "AnimationRuntime.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectIterator.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraActor.h"
#include "NiagaraSystemInstanceController.h"
#include "Engine/OverlapResult.h"
#include "LGLaterOpen.h"

namespace
{
	TAutoConsoleVariable<int32> CVarUE3(TEXT("lg.UE3"), 1, TEXT("UE-3 (round 5): the camera guard, cutscene framing, cutscene HUD, boss retry points and presentation fixes (1); 0 plays as r4 did"));
	TAutoConsoleVariable<int32> CVarR6(TEXT("lg.R6"), 1, TEXT("Round 6: the player-eye fixes (faces framed and in focus, Arin kept seen in boss fights and in frame, props block the lens, dying Mardun on screen, cast looks, the HUD under the defeat fade, the dark ending); 0 plays as round 5 did"));
	TAutoConsoleVariable<int32> CVarR7(TEXT("lg.R7"), 1, TEXT("Round 7: the player-eye and blade fixes (a lens buried in a prop or a snow slab moved out, effects between the lens and Arin hidden, the giant fight framed from Arin's side, faces whole and big enough, the carried pose and gloves, no fire on the fists, no slash crescents or glow sprites, a chain that sags and whips); 0 plays as round 6 did"));
	TAutoConsoleVariable<int32> CVarR8(TEXT("lg.R8"), 1, TEXT("Round 8: blade spec v2 (carried and guard poses, gloves, brand and chain look, thrown brands, sparks), the cutscene lens fixes and a face measured by what a player can see of it; 0 plays as round 7 did"));
	TAutoConsoleVariable<int32> CVarR9(TEXT("lg.R9"), 1, TEXT("Round 9: the hit sparks drawn (their material compiles), the brand's iron fittings and shaded body, the chain's rust and heat, no scorch or ground pool on a brand hit, the play lens kept out of the briars and off the ground, Saska's hood, the brand inserts and the leftover cutscene frames; 0 plays as round 8 did"));
	TAutoConsoleVariable<int32> CVarR10(TEXT("lg.R10"), 1, TEXT("Round 10: Arin's own skin in the Cinderwood (its rim light no longer saturated orange), Saska's cloth hood, the giants' fights framed with their heads in shot and the lens out of their bodies, the rust chain and its warm fade, closed fists with a brand out, both Cyclone chains level, sparks and streaks not white, iron and rawhide fittings; 0 plays as round 9 did"));
	TAutoConsoleVariable<int32> CVarR11(TEXT("lg.R11"), 1, TEXT("Round 11: the brands lit by their own key from the viewer (not the people's rim), Saska's fitted hood and cowl, Arin's forearm gear kept off other speakers' faces, the slim chain coil and its bare iron cuff, the closed fist, the Cyclone lens out of the spin circle, the Thornwarden's bursts seen and kept off Arin; 0 plays as round 10 did"));
	TAutoConsoleVariable<int32> CVarFaceAgain(TEXT("lg.FaceAgain"), 0, TEXT("1: the scenes' older face search looks again every 0.3 s of a spoken line, as until 1.0.48, though the shot grammar films the line (1.0.49, QA)"));
	TAutoConsoleVariable<float> CVarR10HoodScale(TEXT("lg.R10HoodScale"), 0.95f, TEXT("Round 10: Saska's hood's size against the mesh's own (a head 15 cm wide, 2 cm of cloth off it)"));
	TAutoConsoleVariable<float> CVarR10HoodUp(TEXT("lg.R10HoodUp"), 6.f, TEXT("Round 10: the hood's middle above the head bone, cm (up the neck)"));
	TAutoConsoleVariable<float> CVarR10HoodFwd(TEXT("lg.R10HoodFwd"), 2.f, TEXT("Round 10: the hood's middle in front of the head bone, cm"));
	TAutoConsoleVariable<float> CVarR10HoodYaw(TEXT("lg.R10HoodYaw"), 0.f, TEXT("Round 10: Saska's hood turned about her head's up axis, degrees"));
	TAutoConsoleVariable<int32> CVarBotR5(TEXT("lg.BotR5"), 1, TEXT("UE-3 (round 5): the chapter bot's path fixes (1: loot it can walk to, hops that do not land in rock, the log over the ravine for every goal, lock-on steering); 0 walks as the r4 bot did"));

	float Damp(float HalfLife, float Dt) { return 1.f - FMath::Pow(2.f, -Dt / FMath::Max(1e-4f, HalfLife)); }

	// lg.CamSteady: a collision-only box (a static mesh whose actor is hidden in game: the mandir's lamp, door, gate
	// and wall blockers, the sthan's cow block) stops bodies, not sight; no player sees it, so it never hides Arin, never
	// buries the lens and is not scenery crowding it (the mandir walk: the guard raised the view at the lamps for them)
	bool CollisionOnly(const UPrimitiveComponent* C, const AActor* A)
	{
		return A && C && A->IsHidden() && C->IsA<UStaticMeshComponent>() && ULGCameraRig::SteadyOn();
	}
	// the scenes' face light is set for the night and the dusk; in the drum yard's bright day the same light made a
	// white scarf of a wool one and paled Arin's skin past the sand beside him
	TAutoConsoleVariable<float> CVarDrumyardKey(TEXT("lg.DrumyardKey"), 2.4f, TEXT("the scenes' face light in the drum yard, lux at the face (elsewhere 6)"), ECVF_Default);
	bool InDrumyard(const UWorld* W)
	{
		const ALGDrumback* Db = W ? ALGDrumback::Find(W) : nullptr;
		return Db && !Db->IsHidden();
	}

	LGCore::CamSteady::V3 V3Of(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector FOf(const LGCore::CamSteady::V3& V) { return FVector(V.X, V.Y, V.Z); }

	// (LGCore/LGCamSteady.h 14, 15)
	TAutoConsoleVariable<int32> CVarCamSee(TEXT("lg.CamSee"), 1, TEXT("camera3 (needs lg.CamSteady 1): small things (lamp pillars, ropes, bells, the tulsi, urns, banners) do not push the play camera: the arm passes them, the guard's tests ignore them, and one the lens stands in is hidden. 0: they count as before"));
	TAutoConsoleVariable<int32> CVarCamGovern(TEXT("lg.CamGovern"), 1, TEXT("camera3 (needs lg.CamSteady 1): every rule's move of the play view eased in and out, at most 4 cm and 1 degree a frame (lens-in-wall emergencies at once). 0: the rules' view as it comes"));
	// (LGCore/LGCamSteady.h 16)
	TAutoConsoleVariable<int32> CVarCamFollow(TEXT("lg.CamFollow"), 1, TEXT("camera4 (needs lg.CamGovern 1): the governor's plain view follows Arin along the arm, so the spring arm's lag no longer moves the lens nearer or further in one frame when he steps, rolls, is knocked, starts or stops (eased at 4 cm a frame like every rule's move). 0: camera3, the lens held to the arm's own lagged lens"));
	// (LGCore/LGCamSteady.h 17)
	TAutoConsoleVariable<int32> CVarCamRetryCut(TEXT("lg.CamRetryCut"), 1, TEXT("camera5 (needs lg.CamSteady 1): a retry at a giant's arena starts from the plain view behind Arin: the dead fight's giant framing is let go on the respawn's frame (it eased out over half a second from where he died, and the view jumped up to 3.7 m and 19.5 degrees when the giant was spawned again), and the camera manager looks for a boss again that frame. 0: camera4"));
	// (LGCore/LGCamSteady.h 19)
	TAutoConsoleVariable<int32> CVarCamPass(TEXT("lg.CamPass"), 1, TEXT("camera6 (needs lg.CamSteady 1): out of a fight, something that pulls the spring arm in as he walks past or off does not tilt the play view: until 0.6 s after the arm is free the low-lens rule and the frame-keeping nudge's look down wait 0.35 s for their reason to hold, and a lens near his head is not urgent by that alone (the mandir walk dipped 9 to 12 degrees for a second each time he set off from the gate or a lamp pillar). 0: camera5"));
	// (LGCore/LGCamSteady.h 20)
	TAutoConsoleVariable<int32> CVarCamBossSolid(TEXT("lg.CamBossSolid"), 1, TEXT("1.0.50 (needs lg.CamSolid 1; LGCore/LGCamSteady.h 20): in a boss's fight a solid thing that stands over the boss counts as one that stands over Arin: the lens goes round it. 0: Arin alone is asked for"), ECVF_Default);
	TAutoConsoleVariable<int32> CVarCamFoes(TEXT("lg.CamFoes"), 1, TEXT("camera7 (needs lg.CamSolid 1): in play no living foe is put away for the lens: one who stands over Arin or in the lens is gone round by a small turn, a raise or a step in (locked on: a turn of 14 degrees at most, or a step in); a dead one goes only while the lens is inside his body. 0: release F01, any small foe within 90 cm of the line to Arin or 160 cm of the lens is put away at once"));
	TAutoConsoleVariable<int32> CVarCamSolid(TEXT("lg.CamSolid"), 1, TEXT("(needs lg.CamSee 1) nothing solid is hidden in play for standing between the lens and Arin or near the lens; the lens goes round it instead (a small turn first, then over it, then in along the arm), eased, and home once the plain view is clear. 0: camera6, props that cover him 1.2 s are hidden"));
	const FName& SeeTag() { static const FName Tag(TEXT("LGSeeThrough")); return Tag; }
	// (while the guard decides (Play, the wall rules, the governor) see-through props are not there; the QA's measures and
	// the props the guard hides between the lens and him still see them)
	bool GSeeSkip = false;
	struct FSeeSkip
	{
		bool bWas;
		explicit FSeeSkip(bool bOn) : bWas(GSeeSkip) { GSeeSkip = bOn; }
		~FSeeSkip() { GSeeSkip = bWas; }
	};
	bool SkipSee(const UPrimitiveComponent* C) { return GSeeSkip && LGUE3::SeeThrough(C); }

	// the visible geometry between two points (the Visibility channel, complex: rock, roofs, planks, the seal's briars;
	// pawns and the play area's invisible walls do not block it); bodies (skeletal actors) other than the ones ignored
	// are passed through too, so only the world is a blocker
	bool WorldBetween(const UWorld* W, const FVector& A, const FVector& B, float Radius, TArray<const AActor*> Ignore, FHitResult* OutHit = nullptr)
	{
		// (and on the camera channel: the seal's briars and the puzzle parts block only one of the two, and a scene's
		// collision-less props are put on the camera channel by ALGChapterDirector; never the play area's invisible walls)
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGCamGuardLOS), true);
		for (const AActor* I : Ignore) if (I) Q.AddIgnoredActor(I);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		bool bAny = false;
		FHitResult Best;
		// (and the props channel, where scenery with no collision answers only the guard and the QA, not the arm)
		for (const ECollisionChannel Ch : { ECC_Visibility, ECC_Camera, LGUE3::PropsChannel })
			for (int32 Try = 0; Try < 6; ++Try)
			{
				FHitResult Hit;
				const bool bHit = Radius > 0.f ? W->SweepSingleByChannel(Hit, A, B, FQuat::Identity, Ch, FCollisionShape::MakeSphere(Radius), Q)
					: W->LineTraceSingleByChannel(Hit, A, B, Ch, Q);
				if (!bHit) break;
				const AActor* H = Hit.GetActor();
				if (H && (H->IsA<APawn>() || H->IsA<ASkeletalMeshActor>())) { Q.AddIgnoredActor(H); continue; }
				if (CollisionOnly(Hit.GetComponent(), H)) { Q.AddIgnoredActor(H); continue; }
				// (a see-through prop hides nothing the guard acts on)
				if (SkipSee(Hit.GetComponent())) { Q.AddIgnoredComponent(Hit.GetComponent()); continue; }
				// (a part the guard hid, or anything not drawn, hides nothing from a player)
				if (const UPrimitiveComponent* HC = Hit.GetComponent(); HC && LGUE3::R7On() && (HC->bHiddenInGame || !HC->IsVisible())) { Q.AddIgnoredComponent(HC); continue; }
				// (asked only whether, not where: the other channels cannot change the answer)
				if (!OutHit) return true;
				if (!bAny || Hit.Time < Best.Time) Best = Hit;
				bAny = true;
				break;
			}
		if (bAny && OutHit) *OutHit = Best;
		return bAny;
	}

	// the head bone of a visible skeletal part
	const USkeletalMeshComponent* HeadPart(const AActor* A, FName& OutBone)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
		const USkeletalMeshComponent* Any = nullptr;
		for (const USkeletalMeshComponent* C : Parts)
		{
			if (!C || !C->IsVisible() || C->bHiddenInGame || !C->GetSkeletalMeshAsset() || C->GetNumBones() < 10 || C->ComponentHasTag(TEXT("LGProp"))) continue;
			for (const TCHAR* N : { TEXT("head"), TEXT("Head"), TEXT("head_01") })
				if (C->GetBoneIndex(N) != INDEX_NONE) { OutBone = N; return C; }
			Any = C;
		}
		OutBone = NAME_None;
		return Any;
	}

	bool SegmentHitsCapsule(const FVector& A, const FVector& B, const FVector& Bottom, const FVector& Top, float Radius)
	{
		FVector P, Q;
		FMath::SegmentDistToSegmentSafe(A, B, Bottom, Top, P, Q);
		return FVector::DistSquared(P, Q) < Radius * Radius;
	}

	// the live effects a player cannot see through near a point: fire, smoke, flame and explosion bursts (sparks
	// and snow kicks are see-through), as spheres of a third of their bounds, at most 1.2 m (Niagara's bounds are loose,
	// and a burst's component stays active, its bounds unchanged, seconds after its last particle: one only counts for
	// its first 1.5 s); not Arin's own, not the level's placed ambience
	// round 11 pass 2: a cloud's dense part from its bounds (R: the smaller of the sphere and the box's half size) and its
	// system's age: half its bounds at first, growing by half again each second to 3 s, at most 2.5 m
	float CloudRadius(float R, float Age)
	{
		return FMath::Min(R * 0.5f * (1.f + 0.5f * FMath::Clamp(Age, 0.f, 3.f)), 250.f);
	}
	float SystemAge(UNiagaraComponent* N)
	{
		const FNiagaraSystemInstanceControllerPtr Ctl = N ? N->GetSystemInstanceController() : nullptr;
		return Ctl.IsValid() && Ctl->IsValid() ? Ctl->GetAge() : -1.f;
	}
	void LiveVfx(const UWorld* W, const FVector& Near, float Range, const AActor* Skip, TArray<FSphere>& Out, TArray<UNiagaraComponent*>* Comps = nullptr)
	{
		static TMap<TWeakObjectPtr<UNiagaraComponent>, double> FirstSeen;
		const double Now = W->GetTimeSeconds();
		if (FirstSeen.Num() > 400)
			for (auto It = FirstSeen.CreateIterator(); It; ++It) if (!It.Key().IsValid() || Now - It.Value() > 30.0 || Now < It.Value()) It.RemoveCurrent();
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			UNiagaraComponent* N = *It;
			if (!N || N->GetWorld() != W || !N->IsRegistered() || !N->IsActive() || !N->IsVisible() || N->bHiddenInGame || !N->GetAsset()) continue;
			if (Skip && (N->GetAttachmentRootActor() == Skip || N->GetOwner() == Skip)) continue;
			if (const AActor* O = N->GetOwner(); O && O->IsA<ANiagaraActor>()) continue;
			const FString Nm = N->GetAsset()->GetName();
			// (and the boss's impact and slam bursts, kicks and steam: the Thornwarden's hits, NS_EmberImpact, covered
			// Arin by eye in about 10 frames of its fight and no test saw them)
			const bool bR11Burst = LGUE3::R11On() && (Nm.Contains(TEXT("EmberImpact")) || Nm.Contains(TEXT("Impact")) || Nm.Contains(TEXT("Burst")) || Nm.Contains(TEXT("Kick")) || Nm.Contains(TEXT("Steam")));
			if (!(Nm.Contains(TEXT("Fire")) || Nm.Contains(TEXT("Smoke")) || Nm.Contains(TEXT("Flame")) || Nm.Contains(TEXT("Explosion")) || Nm.Contains(TEXT("Mist")) || bR11Burst)) continue;
			// (a spark burst is see-through: not one of them)
			if (bR11Burst && Nm.Contains(TEXT("Spark"))) continue;
			double& T0 = FirstSeen.FindOrAdd(N, Now);
			if (Now < T0) T0 = Now;
			// (a burst's age is its own system's, from its last activation. The fights' bursts come from
			// the Niagara pool (ULGFXSubsystem::Spawn, AutoRelease): a pooled component is reused for burst after burst, and
			// keyed by the component its first sighting stood for every later one, so from 1.5 s after a pooled system's
			// first use none of its bursts counted: the frame log's vfx field stayed empty through the Thornwarden's fight
			// and the guard never moved off his dust)
			double Age = Now - T0;
			if (LGUE3::R11On())
				if (const float Sa = SystemAge(N); Sa >= 0.f) Age = Sa;
			// (a looping one attached to a body, the Thornwarden's flames, counts all the time) (a cloud, an
			// explosion's or an impact's smoke and dust, hangs over the spot for about 3 s, and grows: Arin's own Ash
			// Fury explosion and his slams' concrete dust hid him at 2-3 s old in the Thornwarden's fight, past the 1.5
			// s every burst was counted for and wider than the third of its fixed bounds) (a snow kick is see-through
			// spray, round 7's rule: only a giant's slam kick, scale 1.5 and up, counts, and not as a cloud)
			const bool bKick = Nm.Contains(TEXT("Kick"));
			if (LGUE3::R11On() && bKick && N->GetComponentScale().GetMax() < 1.5f) continue;
			const bool bCloud = LGUE3::R11On() && !bKick && !Nm.Contains(TEXT("Spark")) && (bR11Burst || Nm.Contains(TEXT("Explosion")) || Nm.Contains(TEXT("Smoke")) || Nm.Contains(TEXT("Mist")));
			if (Age > (bCloud ? 3.5 : 1.5) && !N->GetAttachParent()) continue;
			const FBoxSphereBounds& Bd = N->Bounds;
			const float R = FMath::Min(Bd.SphereRadius, static_cast<float>(Bd.BoxExtent.GetMax()));
			if (R < 15.f || R > 800.f || FVector::Dist(Bd.Origin, Near) > Range + R) continue;
			// (a burst's dense part is about half its loose bounds, up to 2.5 m)
			Out.Add(FSphere(Bd.Origin, bCloud ? CloudRadius(R, static_cast<float>(Age)) : bR11Burst ? FMath::Min(R * 0.5f, 250.f) : FMath::Min(R / 3.f, 120.f)));
			if (Comps) Comps->Add(N);
		}
	}
	int32 VfxOver(const TArray<FSphere>& V, const FVector& A, const FVector& B, float Margin = 30.f)
	{
		const float Len = FVector::Dist(A, B);
		if (Len < 1.f) return INDEX_NONE;
		const FVector End = A + (B - A) * FMath::Max(0.f, (Len - Margin) / Len);
		for (int32 I = 0; I < V.Num(); ++I)
			if (FMath::PointDistToSegment(V[I].Center, A, End) < V[I].W) return I;
		return INDEX_NONE;
	}

	// the lens buried in a mesh (a burned log, briars, a barrel, a snow slab): of six rays from 2.5 m out toward
	// the lens, two or more stop on one mesh whose box holds the lens; that mesh (or null)
	UPrimitiveComponent* LensInside(const UWorld* W, const FVector& L, const TArray<const AActor*>& Ignore)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLensInside), true);
		for (const AActor* I : Ignore) if (I) Q.AddIgnoredActor(I);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		TMap<UPrimitiveComponent*, int32> Hits;
		for (const FVector& D : { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector(0.6f, 0.6f, -0.5f) })
			for (const ECollisionChannel Ch : { ECC_Visibility, ECC_Camera, LGUE3::PropsChannel })
			{
				FHitResult Hit;
				if (!W->LineTraceSingleByChannel(Hit, L + D.GetSafeNormal() * 250.f, L, Ch, Q)) continue;
				UPrimitiveComponent* C = Hit.GetComponent();
				const AActor* A = Hit.GetActor();
				if (!C || C->bHiddenInGame || !C->IsVisible() || (A && (A->IsA<APawn>() || A->IsA<ASkeletalMeshActor>())) || CollisionOnly(C, A) || SkipSee(C)) continue;
				if (!C->Bounds.GetBox().ExpandBy(-2.f).IsInside(L)) continue;
				Hits.FindOrAdd(C)++;
				break;
			}
		for (const TPair<UPrimitiveComponent*, int32>& P : Hits) if (P.Value >= 2) return P.Key;
		return nullptr;
	}
}

namespace
{
	// the lens point itself inside blocking scenery (a 6 cm ball on the camera or visibility channel; not bodies, not
	// hidden meshes, not the play area's walls): the face of a thick wall that LensInside's rays from 2.5 m out miss
	bool LensInWall(const UWorld* W, const FVector& L, const AActor* Arin)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLensInWall), true, Arin);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		TArray<FOverlapResult> Ov;
		for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility })
			if (W->OverlapMultiByChannel(Ov, L, FQuat::Identity, Ch, FCollisionShape::MakeSphere(6.f), Q))
				for (const FOverlapResult& O : Ov)
				{
					const UPrimitiveComponent* C = O.GetComponent();
					const AActor* A = O.GetActor();
					if (O.bBlockingHit && C && !C->bHiddenInGame && C->IsVisible() && !(A && (A->IsA<APawn>() || A->IsA<ASkeletalMeshActor>())) && !SkipSee(C)) return true;
				}
		return false;
	}

	// (LGCore/LGLensNear.h): solid scenery a player sees within R of L: blocking on the camera, sight or props
	// channel, drawn, not a body, not the play area's walls (one cliff counts; LensClutter wants two meshes)
	bool SceneryWithin(const UWorld* W, const FVector& L, float R, const AActor* Arin)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLensNear), true, Arin);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		TArray<FOverlapResult> Ov;
		for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility, LGUE3::PropsChannel })
		{
			Ov.Reset();
			if (!W->OverlapMultiByChannel(Ov, L, FQuat::Identity, Ch, FCollisionShape::MakeSphere(R), Q)) continue;
			for (const FOverlapResult& O : Ov)
			{
				const UPrimitiveComponent* C = O.GetComponent();
				const AActor* A = O.GetActor();
				if (O.bBlockingHit && C && !C->bHiddenInGame && C->IsVisible() && !(A && (A->IsA<APawn>() || A->IsA<ASkeletalMeshActor>())) && !SkipSee(C)) return true;
			}
		}
		return false;
	}

	// scenery within R of the lens a player would see as a wall of mesh (the briar thickets of the Cinderwood
	// road: their bushes answer only the props channel, so the arm's sweep passed through them and the guard's search
	// stood the lens among their stems, 20 cm off the snow, for 1-1.5 s twice in the scouts2 fight): static meshes only,
	// not bodies, not the play area's walls, not the ground's own landscape
	int32 LensClutter(const UWorld* W, const FVector& L, float R, const TArray<const AActor*>& Ignore)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLensClutter), false);
		for (const AActor* I : Ignore) if (I) Q.AddIgnoredActor(I);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		TSet<const UPrimitiveComponent*> Seen;
		for (const ECollisionChannel Ch : { ECC_Visibility, ECC_Camera, LGUE3::PropsChannel })
		{
			TArray<FOverlapResult> Ov;
			W->OverlapMultiByChannel(Ov, L, FQuat::Identity, Ch, FCollisionShape::MakeSphere(R), Q);
			for (const FOverlapResult& O : Ov)
			{
				const UPrimitiveComponent* C = O.GetComponent();
				const AActor* A = O.GetActor();
				if (!C || !C->IsA<UStaticMeshComponent>() || C->bHiddenInGame || !C->IsVisible() || (A && (A->IsA<APawn>() || A->IsA<ASkeletalMeshActor>())) || CollisionOnly(C, A) || SkipSee(C)) continue;
				Seen.Add(C);
			}
		}
		return Seen.Num();
	}

	// (-devUE3=0 / -devBotR5=0 on the command line set them before the first map's BeginPlay; -ExecCmds runs later)
	void ReadCommandLine()
	{
		static bool bRead = false;
		if (bRead) return;
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devUE3="), V)) CVarUE3->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devBotR5="), V)) CVarBotR5->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR6="), V)) CVarR6->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR7="), V)) CVarR7->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR8="), V)) CVarR8->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR9="), V)) CVarR9->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR10="), V)) CVarR10->Set(V, ECVF_SetByCommandline);
		if (FParse::Value(LGLaunch::Line(), TEXT("devR11="), V)) CVarR11->Set(V, ECVF_SetByCommandline);
	}
}

bool LGUE3::On() { ReadCommandLine(); return CVarUE3.GetValueOnGameThread() != 0; }
bool LGUE3::BotOn() { ReadCommandLine(); return CVarBotR5.GetValueOnGameThread() != 0; }
bool LGUE3::R6On() { ReadCommandLine(); return CVarR6.GetValueOnGameThread() != 0; }
bool LGUE3::R7On() { ReadCommandLine(); return R6On() && CVarR7.GetValueOnGameThread() != 0; }
bool LGUE3::R8On() { ReadCommandLine(); return R7On() && CVarR8.GetValueOnGameThread() != 0; }
bool LGUE3::R9On() { ReadCommandLine(); return R8On() && CVarR9.GetValueOnGameThread() != 0; }
bool LGUE3::R10On() { ReadCommandLine(); return R9On() && CVarR10.GetValueOnGameThread() != 0; }
bool LGUE3::R11On() { ReadCommandLine(); return R10On() && CVarR11.GetValueOnGameThread() != 0; }

// (LGCore/LGCamSteady.h 14, 15): -devCamSee=0 / -devCamGovern=0 on the command line set them before the first frame
bool LGUE3::SeeOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamSee="), V)) CVarCamSee->Set(V, ECVF_SetByCommandline);
	}
	return ULGCameraRig::SteadyOn() && CVarCamSee.GetValueOnGameThread() != 0;
}
bool LGUE3::GovernOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamGovern="), V)) CVarCamGovern->Set(V, ECVF_SetByCommandline);
	}
	return ULGCameraRig::SteadyOn() && CVarCamGovern.GetValueOnGameThread() != 0;
}
// (LGCore/LGCamSteady.h 16): -devCamFollow=0 plays camera3's governor
bool LGUE3::FollowOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamFollow="), V)) CVarCamFollow->Set(V, ECVF_SetByCommandline);
	}
	return GovernOn() && CVarCamFollow.GetValueOnGameThread() != 0;
}
// (LGCore/LGCamSteady.h 17): -devCamRetryCut=0 plays camera4's retries
bool LGUE3::RetryCutOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamRetryCut="), V)) CVarCamRetryCut->Set(V, ECVF_SetByCommandline);
	}
	return ULGCameraRig::SteadyOn() && CVarCamRetryCut.GetValueOnGameThread() != 0;
}
// (LGCore/LGCamSteady.h 19): -devCamPass=0 plays camera5's rules
bool LGUE3::PassOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamPass="), V)) CVarCamPass->Set(V, ECVF_SetByCommandline);
	}
	return ULGCameraRig::SteadyOn() && CVarCamPass.GetValueOnGameThread() != 0;
}
// (LGCore/LGCamSteady.h 20): -devCamSolid=0 plays camera6's hides
bool LGUE3::SolidOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamSolid="), V)) CVarCamSolid->Set(V, ECVF_SetByCommandline);
	}
	return SeeOn() && CVarCamSolid.GetValueOnGameThread() != 0;
}
// (LGCore/LGCamSteady.h 20b): -devCamFoes=0 plays release F01's foe hides
bool LGUE3::FoesOn()
{
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		int32 V = 1;
		if (FParse::Value(LGLaunch::Line(), TEXT("devCamFoes="), V)) CVarCamFoes->Set(V, ECVF_SetByCommandline);
	}
	return SolidOn() && CVarCamFoes.GetValueOnGameThread() != 0;
}
bool LGUE3::SeeThrough(const UPrimitiveComponent* C) { return C && C->ComponentHasTag(SeeTag()) && SeeOn(); }
bool LGUE3::SweepLens(const UWorld* W, FHitResult& Hit, const FVector& From, const FVector& To, ECollisionChannel Channel, float Radius, const FCollisionQueryParams& Params)
{
	// (the first hit that is not a see-through prop; past six of them in a row the line is taken as clear)
	FCollisionQueryParams Q = Params;
	for (int32 Try = 0; Try < 6; ++Try)
	{
		if (!W->SweepSingleByChannel(Hit, From, To, FQuat::Identity, Channel, FCollisionShape::MakeSphere(Radius), Q)) return false;
		if (!SeeThrough(Hit.GetComponent())) return true;
		Q.AddIgnoredComponent(Hit.GetComponent());
	}
	Hit = FHitResult();
	return false;
}

static TAutoConsoleVariable<float> CVarCapUp(TEXT("lg.CapUp"), 10.f, TEXT("part 12: a cap's rim over the head bone, cm"));
static TAutoConsoleVariable<float> CVarCapFwd(TEXT("lg.CapFwd"), 1.f, TEXT("part 12: and before it, cm"));

void LGUE3::AddCap(USkeletalMeshComponent* Body, const FString& Mesh, float Up, float Fwd, float Size)
{
	UStaticMesh* M = Body ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Mesh, *FPaths::GetCleanFilename(Mesh)), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	const int32 I = Body && Body->GetSkeletalMeshAsset() ? Body->GetSkeletalMeshAsset()->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
	if (!M || I == INDEX_NONE)
	{
		UE_LOG(LogLastGod, Warning, TEXT("Cap: %s is missing or %s has no head"), *Mesh, *GetNameSafe(Body));
		return;     // (the hood stays: in his data it is red)
	}
	for (UActorComponent* Part : Body->GetOwner()->GetComponents())
		if (UStaticMeshComponent* Hood = Cast<UStaticMeshComponent>(Part); Hood && Hood->GetName() == TEXT("HeadHoodR11")) Hood->SetVisibility(false);
	const FQuat Undo = FAnimationRuntime::GetComponentSpaceTransformRefPose(Body->GetSkeletalMeshAsset()->GetRefSkeleton(), I).GetRotation().Inverse();
	UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(Body->GetOwner(), TEXT("PersonCap"));
	P->SetStaticMesh(M);
	P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P->SetupAttachment(Body, TEXT("head"));
	P->RegisterComponent();
	P->SetRelativeTransform(FTransform(Undo, Undo.RotateVector(FVector(0.f, CVarCapFwd.GetValueOnGameThread() + Fwd, CVarCapUp.GetValueOnGameThread() + Up)), FVector(Size)));
	P->LightingChannels = Body->LightingChannels;
	P->bCastDynamicShadow = false;
}

static TAutoConsoleVariable<int32> CVarHelmEyes(TEXT("lg.HelmEyes"), 1, TEXT("eyes behind the open helm of a scene person (0: the bare skin behind it, as before)"));

void LGUE3::AddHelmEyes(USkeletalMeshComponent* Body, const FString& Mesh, float CullCm)
{
	if (CVarHelmEyes.GetValueOnGameThread() == 0 || !Body || !Body->GetOwner() || !Body->GetSkeletalMeshAsset() || Body->GetBoneIndex(TEXT("head")) == INDEX_NONE) return;
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Mesh, *FPaths::GetCleanFilename(Mesh)), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const FReferenceSkeleton& HelmRef = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 I = HelmRef.FindBoneIndex(TEXT("head"));
	if (!M || I == INDEX_NONE)
	{
		// (said once a session: a build made without the import, Scripts/import_helm_eyes.py, must not pass for a mended one)
		static bool bSaid = false;
		if (!M && !bSaid) UE_LOG(LogLastGod, Warning, TEXT("HelmEyes: %s is not in this build: %s looks out of bare skin, and so does everybody in that helm"), *Mesh, *GetNameSafe(Body->GetOwner()));
		bSaid |= !M;
		return;
	}
	UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(Body->GetOwner(), TEXT("HelmEyes"));
	P->SetStaticMesh(M);
	P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P->SetupAttachment(Body, TEXT("head"));
	P->RegisterComponent();
	// (as the hood: the sheet's origin is the bone's rest place, so only the bone's reference rotation is undone)
	P->SetRelativeTransform(FTransform(FAnimationRuntime::GetComponentSpaceTransformRefPose(HelmRef, I).GetRotation().Inverse()));
	P->LightingChannels = Body->LightingChannels;
	// (it lies inside the helm: it throws no shadow, and nothing is asked of the camera's guard or of the lens)
	P->SetCastShadow(false);
	P->SetGenerateOverlapEvents(false);
	P->SetCanEverAffectNavigation(false);
	if (CullCm > 0.f) P->SetCullDistance(CullCm);
}

void LGUE3::AddHeadWrap(USkeletalMeshComponent* Body)
{
	if (!Body || Body->GetBoneIndex(TEXT("head")) == INDEX_NONE) return;
	// a hood and a cowl fitted to this body (Scripts/blender_r11_parts.py), built in its own rest-pose space, so
	// each rides its bone with the inverse of that bone's reference pose and no hand-set offsets. Rounds 8-10 hung a rigid
	// shape on runtime offsets (round 10's "forward" cvar moved the hood sideways, the body being turned a quarter) and the
	// face mesh's own stepped open edge showed in front of it, with a temple hole where one side opened
	if (LGUE3::R11On() && Body->GetSkeletalMeshAsset())
	{
		UStaticMesh* HoodM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/V02/Saska/SM_SaskaHoodR11.SM_SaskaHoodR11"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UStaticMesh* CowlM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/V02/Saska/SM_SaskaCowlR11.SM_SaskaCowlR11"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInterface* Wool = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/V02/Saska/MI_SaskaWoolR11.MI_SaskaWoolR11"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
		auto Wear = [&](UStaticMesh* M, const TCHAR* Bone, const TCHAR* Name, const FLinearColor& Tint) -> UStaticMeshComponent*
		{
			const int32 I = Ref.FindBoneIndex(Bone);
			if (!M || I == INDEX_NONE || Body->GetBoneIndex(Bone) == INDEX_NONE) return nullptr;
			const FTransform BoneRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I);
			UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(Body->GetOwner(), Name);
			P->SetStaticMesh(M);
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			P->SetupAttachment(Body, Bone);
			P->RegisterComponent();
			// (the mesh's origin is the bone's rest position, so only the bone's reference rotation is undone: a 1.6 m offset
			// in the relative transform was scaled along the bone's own axes by the body's non-uniform build, about 2 cm off)
			P->SetRelativeTransform(FTransform(BoneRef.GetRotation().Inverse()));
			if (Wool)
				if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Wool, P))
				{
					Mid->SetVectorParameterValue(TEXT("Tint"), Tint);
					P->SetMaterial(0, Mid);
				}
			P->LightingChannels = Body->LightingChannels;
			P->bCastDynamicShadow = true;
			return P;
		};
		// (undyed wool: the hood a shade lighter than the cowl)
		UStaticMeshComponent* Hood = Wear(HoodM, TEXT("head"), TEXT("HeadHoodR11"), FLinearColor(1.f, 1.f, 1.f));
		UStaticMeshComponent* Cowl = Wear(CowlM, TEXT("spine_05"), TEXT("CowlR11"), FLinearColor(0.82f, 0.8f, 0.78f));
		if (Hood)
		{
			UE_LOG(LogLastGod, Log, TEXT("HeadHoodR11 on %s: at %s (head %s), %.0f cm across; cowl %s"), *GetNameSafe(Body->GetOwner()), *Hood->Bounds.Origin.ToCompactString(), *Body->GetBoneLocation(TEXT("head")).ToCompactString(), Hood->Bounds.SphereRadius * 2.f, Cowl ? *Cowl->Bounds.Origin.ToCompactString() : TEXT("none"));
			return;
		}
	}
	// one cloth hood (Scripts/blender_hood_r10.py): round 9's two spheres read as two smooth brown balloons with
	// the cut helmet's pale skull edges at the brow, and as a black disc from behind. The hood closes over the brow, opens
	// an oval round the face, hugs the neck and falls as a folded cowl onto the shoulders, in a woven wool
	if (LGUE3::R10On())
		if (UStaticMesh* Hood = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/V02/SM_HoodR10.SM_HoodR10"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
												UStaticMeshComponent* H = NewObject<UStaticMeshComponent>(Body->GetOwner(), TEXT("HeadHood"));
			H->SetStaticMesh(Hood);
			H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			H->SetupAttachment(Body, TEXT("head"));
			H->RegisterComponent();
			const FQuat HeadQ = Body->GetBoneQuaternion(TEXT("head"), EBoneSpaces::WorldSpace);
			const FVector Up = HeadQ.UnrotateVector(FVector::UpVector);
			FVector Fwd = HeadQ.UnrotateVector(Body->GetOwner()->GetActorRightVector().RotateAngleAxis(-90.f, FVector::UpVector));
			Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
			const float S = 1.f / FMath::Max(0.3f, static_cast<float>(Body->GetComponentScale().Z));
			H->SetRelativeLocation((Up * CVarR10HoodUp.GetValueOnGameThread() + Fwd * CVarR10HoodFwd.GetValueOnGameThread()) * S);
			// (the glTF import turns the mesh's face down its +Y, its crown up +Z; lg.R10HoodYaw turns it about the crown)
						H->SetRelativeRotation(FRotationMatrix::MakeFromYZ(Fwd.RotateAngleAxis(CVarR10HoodYaw.GetValueOnGameThread(), Up), Up).Rotator());
			H->SetRelativeScale3D(FVector(CVarR10HoodScale.GetValueOnGameThread() * S));
			if (UMaterialInterface* Cloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_EnvCloth.MI_EnvCloth"), nullptr, LOAD_NoWarn | LOAD_Quiet))
				if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Cloth, H))
				{
					// (undyed brown-grey wool, its weave a few centimetres across, no snow on the crown)
					M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.46f, 0.38f, 0.31f));
					M->SetScalarParameterValue(TEXT("Tiling"), 2.f);
					M->SetScalarParameterValue(TEXT("SnowAmount"), 0.f);
					M->SetScalarParameterValue(TEXT("Desaturate"), 0.2f);
					H->SetMaterial(0, M);
				}
			H->LightingChannels = Body->LightingChannels;
			H->bCastDynamicShadow = true;
			UE_LOG(LogLastGod, Log, TEXT("HeadHood on %s: at %s (head %s), %.0f cm across"), *GetNameSafe(Body->GetOwner()), *H->GetComponentLocation().ToCompactString(), *Body->GetBoneLocation(TEXT("head")).ToCompactString(), H->Bounds.SphereRadius * 2.f);
			return;
		}
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BrandIron.M_BrandIron"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Sphere || !Base) return;
	UStaticMeshComponent* Wrap = NewObject<UStaticMeshComponent>(Body->GetOwner(), TEXT("HeadWrap"));
	Wrap->SetStaticMesh(Sphere);
	Wrap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wrap->SetupAttachment(Body, TEXT("head"));
	Wrap->RegisterComponent();
	// the crown: the head bone's own axes (the mannequin's head bone runs up the neck along +X): 11 cm up it, a little
	// back, about a head across
	const FVector Up = Body->GetBoneQuaternion(TEXT("head"), EBoneSpaces::WorldSpace).UnrotateVector(FVector::UpVector);
	const FVector Fwd = Body->GetBoneQuaternion(TEXT("head"), EBoneSpaces::WorldSpace).UnrotateVector(Body->GetOwner()->GetActorRightVector().RotateAngleAxis(-90.f, FVector::UpVector));
	const float S = 1.f / FMath::Max(0.3f, static_cast<float>(Body->GetComponentScale().Z));
	Wrap->SetRelativeLocation((Up * 10.5f - Fwd * 1.5f) * S);
	Wrap->SetRelativeRotation(FRotationMatrix::MakeFromX(Up).Rotator());
	Wrap->SetRelativeScale3D(FVector(0.16f, 0.205f, 0.215f) * S);
	// a hood, not a cap: round 8's 20 cm dome sat on top of the skull like a mushroom with the helmet's square
	// cut showing under its front. The crown piece now hugs the head (17 x 19 cm) and comes down the brow to the hairline;
	// a second piece falls from the back of the skull to the nape, so it reads as cloth over the head and neck
	const bool bR9 = LGUE3::R9On();
	UStaticMeshComponent* Back = nullptr;
	if (bR9)
	{
		Wrap->SetRelativeLocation((Up * 8.5f + Fwd * 0.8f) * S);
		Wrap->SetRelativeScale3D(FVector(0.175f, 0.172f, 0.192f) * S);
		Back = NewObject<UStaticMeshComponent>(Body->GetOwner(), TEXT("HeadWrapBack"));
		Back->SetStaticMesh(Sphere);
		Back->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Back->SetupAttachment(Body, TEXT("head"));
		Back->RegisterComponent();
		Back->SetRelativeLocation((Up * 2.5f - Fwd * 5.5f) * S);
		Back->SetRelativeRotation(FRotationMatrix::MakeFromX(Up).Rotator());
		Back->SetRelativeScale3D(FVector(0.20f, 0.155f, 0.13f) * S);
	}
	if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Wrap))
	{
		// (a slate wool wrap, matte)
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.045f, 0.05f, 0.058f));
		M->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		M->SetScalarParameterValue(TEXT("Roughness"), 0.92f);
		M->SetScalarParameterValue(TEXT("Specular"), 0.25f);
		M->SetVectorParameterValue(TEXT("Ember"), FLinearColor::Black);
		// (undyed brown wool, not a slate dome)
		if (bR9)
		{
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.052f, 0.036f, 0.024f));
			M->SetScalarParameterValue(TEXT("Roughness"), 1.f);
			M->SetScalarParameterValue(TEXT("Specular"), 0.15f);
		}
		Wrap->SetMaterial(0, M);
		if (Back) Back->SetMaterial(0, M);
	}
	Wrap->LightingChannels = Body->LightingChannels;
	if (Back) Back->LightingChannels = Body->LightingChannels;
	UE_LOG(LogLastGod, Log, TEXT("HeadWrap on %s: at %s (head %s), %.0f cm across"), *GetNameSafe(Body->GetOwner()), *Wrap->GetComponentLocation().ToCompactString(), *Body->GetBoneLocation(TEXT("head")).ToCompactString(), Wrap->Bounds.SphereRadius * 2.f);
}

FBox LGUE3::BodyBox(const AActor* A)
{
	// the visible skeletal parts only (Arin carries components with far larger bounds: the snow box riding the lens,
	// the tethers' ribbons; a body box from them made him "50 m tall" and pushed the lens 50 m away)
	FBox Box(ForceInit);
	if (!A) return Box;
	TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
	for (const USkeletalMeshComponent* C : Parts)
		if (C && C->IsVisible() && !C->bHiddenInGame && C->GetSkeletalMeshAsset() && C->IsRegistered() && !C->ComponentHasTag(TEXT("LGProp"))) Box += C->Bounds.GetBox();
	if (!Box.IsValid) Box = A->GetComponentsBoundingBox(false);
	return Box;
}

bool LGUE3::BodyPoints(const AActor* A, FVector& Head, FVector& Chest, float& Height)
{
	if (!A) return false;
	const FBox Box = BodyBox(A);
	if (!Box.IsValid) return false;
	FName Bone;
	const USkeletalMeshComponent* Part = HeadPart(A, Bone);
	if (Part && !Bone.IsNone()) Head = Part->GetBoneLocation(Bone);
	else Head = FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z - Box.GetExtent().Z * 0.16f);
	Height = FMath::Max(40.f, (Head.Z - Box.Min.Z) * 1.08f);
	Chest = Head - FVector(0.f, 0.f, Height * 0.2f);
	return true;
}

AActor* LGUE3::SpeakerBody(const UWorld* World, const FString& Name)
{
	if (!World || Name.IsEmpty()) return nullptr;
	if (Name == TEXT("Arin")) return UGameplayStatics::GetPlayerPawn(World, 0);
	// the scene's own people by name (ALGChapterDirector's "people")
	if (const ALGGameMode* M = World->GetAuthGameMode<ALGGameMode>(); M && M->GetDirector())
		if (AActor* P = M->GetDirector()->FindCutPerson(Name); P && !P->IsHidden()) return P;
	// a boss by its kind, standing in the scene
	const ELGFoeKind Kind = Name == TEXT("Veyr") ? ELGFoeKind::Veyr : Name == TEXT("Mardun") ? ELGFoeKind::Mardun : Name == TEXT("Thornwarden") ? ELGFoeKind::Thornwarden : ELGFoeKind::Raider;
	if (Kind != ELGFoeKind::Raider)
		for (TActorIterator<ALGEnemy> It(const_cast<UWorld*>(World)); It; ++It)
			if (It->GetKind() == Kind && !It->IsHidden()) return *It;
	// the scene's own people (Saska, Tallow, Fenk, Mardun rising): the bodies the sequence spawned
	if (Name == TEXT("Saska") || Name == TEXT("Tallow") || Name == TEXT("Fenk") || Name == TEXT("Mardun"))
		if (const ALGGameMode* M = World->GetAuthGameMode<ALGGameMode>(); M && M->GetDirector())
			for (const TWeakObjectPtr<AActor>& A : M->GetDirector()->GetCutActors())
				if (A.IsValid() && !A->IsHidden()) return A.Get();
	// the father: the village's standing (or laid) body in Arin's likeness
	if (Name == TEXT("Father"))
		for (TActorIterator<ASkeletalMeshActor> It(const_cast<UWorld*>(World)); It; ++It)
		{
			const USkeletalMeshComponent* C = It->GetSkeletalMeshComponent();
			if (C && C->GetSkeletalMeshAsset() && C->GetSkeletalMeshAsset()->GetName() == TEXT("SKM_Arin") && !It->IsHidden()) return *It;
		}
	return nullptr;
}

bool LGUE3::GSceneRollAllowed = false;

bool LGUE3::Project(const FVector& P, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, FVector2D& Out)
{
	const FVector L = Rot.UnrotateVector(P - Lens);
	if (L.X <= 1.f) return false;
	const float T = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FovDeg, 5.f, 170.f)) * 0.5f);
	Out = FVector2D(L.Y / (L.X * T), L.Z / (L.X * T / FMath::Max(0.1f, Aspect)));
	return true;
}

// ---------------------------------------------------------------- what a player sees
namespace
{
	// the visible skeletal parts of a body with a real skeleton
	void SkeletalParts(const AActor* A, TArray<const USkeletalMeshComponent*>& Out)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
		for (const USkeletalMeshComponent* C : Parts)
			if (C && C->IsRegistered() && C->IsVisible() && !C->bHiddenInGame && C->GetSkeletalMeshAsset() && C->GetNumBones() >= 10 && !C->ComponentHasTag(TEXT("LGProp"))) Out.Add(C);
	}
	enum class EPart : uint8 { None, Torso, Head, Arm, Hand, Leg, Foot };
	EPart PartOf(const FString& N)
	{
		if (N.StartsWith(TEXT("ik")) || N.StartsWith(TEXT("vb")) || N.Contains(TEXT("twist")) || N.Contains(TEXT("weapon")) || N.Contains(TEXT("prop")) || N == TEXT("root")) return EPart::None;
		for (const TCHAR* F : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb"), TEXT("metacarpal"), TEXT("ball") }) if (N.Contains(F)) return EPart::None;
		if (N.Contains(TEXT("head"))) return EPart::Head;
		if (N.Contains(TEXT("spine")) || N.Contains(TEXT("pelvis")) || N.Contains(TEXT("neck"))) return EPart::Torso;
		if (N.Contains(TEXT("hand"))) return EPart::Hand;
		if (N.Contains(TEXT("upperarm")) || N.Contains(TEXT("lowerarm"))) return EPart::Arm;
		if (N.Contains(TEXT("foot"))) return EPart::Foot;
		if (N.Contains(TEXT("thigh")) || N.Contains(TEXT("calf"))) return EPart::Leg;
		return EPart::None;
	}

	// the bones that make a body's capsules, read from their names once a mesh. Every bone's name was made lower case
	// and searched for some twenty words each time a lens asked for a body, which in one search for a speaker's face is
	// 49 lenses times everybody there
	struct FCapsuleBone { FName Bone, Parent, Mid; EPart Part = EPart::None; bool bUpper = false, bCalf = false, bFromClavicle = false, bFromPelvis = false; };
	const TArray<FCapsuleBone>& CapsuleBones(const USkeletalMesh* Mesh)
	{
		static TMap<FObjectKey, TArray<FCapsuleBone>> Known;
		if (const TArray<FCapsuleBone>* Have = Known.Find(Mesh)) return *Have;
		TArray<FCapsuleBone>& Out = Known.Add(Mesh);
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		for (int32 B = 1; B < Ref.GetNum(); ++B)
		{
			const int32 P = Ref.GetParentIndex(B);
			if (P == INDEX_NONE) continue;
			const FString N = Ref.GetBoneName(B).ToString().ToLower();
			FCapsuleBone Row;
			Row.Part = PartOf(N);
			if (Row.Part == EPart::None) continue;
			const FString PN = Ref.GetBoneName(P).ToString().ToLower();
			Row.Bone = Ref.GetBoneName(B);
			Row.Parent = Ref.GetBoneName(P);
			Row.bUpper = N.Contains(TEXT("upper"));
			Row.bCalf = N.Contains(TEXT("calf"));
			Row.bFromClavicle = PN.Contains(TEXT("clavicle"));
			Row.bFromPelvis = PN.Contains(TEXT("pelvis"));
			// the hand reaches past its bone: on to the middle finger's base
			const FName Mid = N.EndsWith(TEXT("_l")) ? FName(TEXT("middle_01_l")) : FName(TEXT("middle_01_r"));
			if (Row.Part == EPart::Hand && Ref.FindBoneIndex(Mid) != INDEX_NONE) Row.Mid = Mid;
			Out.Add(Row);
		}
		return Out;
	}
}

void LGUE3::BodyCapsules(const AActor* Body, TArray<FCapsule>& Out, bool bArmsOnly, float Bulk, const USkeletalMeshComponent* Only)
{
	TArray<const USkeletalMeshComponent*> Parts;
	if (Only) Parts.Add(Only);
	else SkeletalParts(Body, Parts);
	for (const USkeletalMeshComponent* C : Parts)
	{
		const FReferenceSkeleton& Ref = C->GetSkeletalMeshAsset()->GetRefSkeleton();
		// the body's height: its head bone over its lowest foot, else its bounds
		const int32 HeadI = Ref.FindBoneIndex(TEXT("head"));
		float Feet = C->Bounds.GetBox().Min.Z;
		const float Top = HeadI != INDEX_NONE ? static_cast<float>(C->GetBoneLocation(TEXT("head")).Z) + 12.f * C->GetComponentScale().Z : C->Bounds.GetBox().Max.Z;
		float H = FMath::Max(60.f, Top - Feet);
		// (a body lying down has its head as low as its feet: its height from the body's own length, else the
		// dying father's arms came out as 2 cm capsules and his forearm across his chin hid nothing in any test)
		if (Top - Feet < 100.f)
		{
			const FVector Ext = C->Bounds.GetBox().GetSize();
			H = FMath::Max(H, FMath::Min(220.f, FMath::Max3(Ext.X, Ext.Y, Ext.Z) * 0.95f));
		}
		for (const FCapsuleBone& B : CapsuleBones(C->GetSkeletalMeshAsset()))
		{
			const EPart Part = B.Part;
			if (bArmsOnly && Part != EPart::Arm && Part != EPart::Hand) continue;
			// (an upper arm from the clavicle: the shoulder is in the torso already)
			if ((Part == EPart::Arm && B.bFromClavicle) || (Part == EPart::Leg && B.bFromPelvis && bArmsOnly)) continue;
			const FVector A = C->GetBoneLocation(B.Parent);
			FVector Bp = C->GetBoneLocation(B.Bone);
			float R = 0.f;
			switch (Part)
			{
			case EPart::Torso: R = 0.10f * H; break;
			case EPart::Head: R = 0.065f * H; Bp += FVector(0.f, 0.f, 0.05f * H); break;
			case EPart::Arm: R = (B.bUpper ? 0.042f : 0.034f) * H; break;
			case EPart::Hand: R = 0.032f * H; break;
			case EPart::Leg: R = (B.bCalf ? 0.048f : 0.04f) * H; break;
			case EPart::Foot: R = 0.03f * H; break;
			default: break;
			}
			if (Part == EPart::Hand && !B.Mid.IsNone()) Out.Add({ Bp, C->GetBoneLocation(B.Mid) + (C->GetBoneLocation(B.Mid) - Bp) * 0.6f, R * Bulk });
			Out.Add({ A, Bp, R * Bulk });
		}
	}
}

bool LGUE3::SegmentBlocked(const FVector& From, const FVector& To, const TArray<FCapsule>& Caps, float Margin)
{
	const float Len = FVector::Dist(From, To);
	if (Len < 1.f) return false;
	// (the part of the line short of the target itself: a capsule round the target does not hide it)
	const FVector End = From + (To - From) * FMath::Max(0.f, (Len - Margin) / Len);
	for (const FCapsule& K : Caps)
	{
		FVector P, Q;
		FMath::SegmentDistToSegmentSafe(From, End, K.A, K.B, P, Q);
		if (FVector::DistSquared(P, Q) < K.R * K.R) return true;
	}
	return false;
}

float LGUE3::BodyCm(const AActor* Body, const FVector& P)
{
	TArray<FCapsule> Caps;
	BodyCapsules(Body, Caps);
	// (one the camera rig has put away shows no part: his own mesh, so that he measures the same while he is away)
	if (const ACharacter* Ch = Cast<ACharacter>(Body); Ch && !Caps.Num() && PutAway(Body) && Ch->GetMesh()->IsRegistered() && Ch->GetMesh()->GetSkeletalMeshAsset()) BodyCapsules(Body, Caps, false, 1.f, Ch->GetMesh());
	float Best = 1000.f;
	for (const FCapsule& K : Caps) Best = FMath::Min(Best, static_cast<float>(FMath::PointDistToSegment(P, K.A, K.B)) - K.R);
	return Best;
}

bool LGUE3::PutAway(const AActor* Body)
{
	const ACharacter* C = Cast<ACharacter>(Body);
	return C && C->GetMesh() && C->GetMesh()->bHiddenInGame;
}

namespace
{
	// his points a view is judged by, in the order they are judged (bFew: the five of the searches)
	using FMarks = TArray<FVector, TInlineAllocator<12>>;
	void ArinMarks(const AActor* Arin, bool bFew, FMarks& Out)
	{
		TArray<const USkeletalMeshComponent*> Parts;
		SkeletalParts(Arin, Parts);
		if (!Parts.Num()) return;
		const USkeletalMeshComponent* C = Parts[0];
		static const FName Head(TEXT("head"));
		static const FName Full[] = { Head, TEXT("spine_03"), TEXT("pelvis"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("foot_l"), TEXT("foot_r") };
		static const FName Few[] = { Head, TEXT("spine_03"), TEXT("pelvis"), TEXT("hand_r"), TEXT("foot_l") };
		for (const FName& Bone : bFew ? MakeArrayView(Few) : MakeArrayView(Full))
			if (C->GetBoneIndex(Bone) != INDEX_NONE) Out.Add(C->GetBoneLocation(Bone) + FVector(0.f, 0.f, Bone == Head ? 8.f : 0.f));
	}
	bool MarkInFrame(const FVector& P, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, float FrameX, float FrameY)
	{
		FVector2D Sc;
		return LGUE3::Project(P, Lens, Rot, FovDeg, Aspect, Sc) && FMath::Abs(Sc.X) <= FrameX && FMath::Abs(Sc.Y) <= FrameY;
	}

	// the share of his points a lens sees, or under 0 as soon as that lens cannot beat Best any more. Score(share) must
	// not fall as the share grows. The lines through the world, the dear part, come last
	template <typename FScore>
	float SeenIfBetter(const UWorld* W, const AActor* Arin, const FMarks& Marks, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, const TArray<LGUE3::FCapsule>& Blockers, const TArray<FSphere>* Vfx, float Best, const FScore& Score, bool bAll, int32& Lines)
	{
		TArray<FVector, TInlineAllocator<12>> May;
		for (const FVector& P : Marks)
			if (MarkInFrame(P, Lens, Rot, FovDeg, Aspect, 0.98f, 0.98f) && !LGUE3::SegmentBlocked(Lens, P, Blockers, 8.f) && !(Vfx && VfxOver(*Vfx, Lens, P) != INDEX_NONE)) May.Add(P);
		int32 Left = May.Num();
		auto Share = [&] { return Marks.Num() ? float(Left) / Marks.Num() : 0.f; };
		if (!bAll && Score(Share()) <= Best) return -1.f;
		for (const FVector& P : May)
		{
			++Lines;
			if (!WorldBetween(W, Lens, P, 0.f, { Arin })) continue;
			--Left;
			if (!bAll && Score(Share()) <= Best) return -1.f;
		}
		return Share();
	}
}

LGUE3::FBodySeen LGUE3::ArinSeen(const UWorld* World, const AActor* Arin, const FVector& Lens, const FRotator& Rot, float FovDeg, float Aspect, const TArray<FCapsule>& Blockers, float FrameX, float FrameY, bool bReduced, const TArray<FSphere>* Vfx)
{
	FBodySeen S;
	FMarks Marks;
	if (World) ArinMarks(Arin, bReduced, Marks);
	for (const FVector& P : Marks)
	{
		++S.Points;
		if (!MarkInFrame(P, Lens, Rot, FovDeg, Aspect, FrameX, FrameY)) continue;
		++S.InFrame;
		if (SegmentBlocked(Lens, P, Blockers, 8.f)) continue;
		if (Vfx && VfxOver(*Vfx, Lens, P) != INDEX_NONE) continue;
		if (WorldBetween(World, Lens, P, 0.f, { Arin })) continue;
		++S.Visible;
	}
	return S;
}

bool LGUE3::EyePoint(const AActor* Body, FVector& Eye, FVector& Face, float& Scale)
{
	FName Bone;
	const USkeletalMeshComponent* C = Body ? HeadPart(Body, Bone) : nullptr;
	if (!C || Bone.IsNone()) return false;
	// the face's direction: the mesh faces +Y in its own space at the reference pose (the mannequin's rig and the hero
	// bodies' alike); the head bone carries that round as the head turns
	const FReferenceSkeleton& Ref = C->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 I = Ref.FindBoneIndex(Bone);
	if (I == INDEX_NONE) return false;
	const FTransform RefCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I);
	const FVector Local = RefCS.GetRotation().UnrotateVector(FVector(0.f, 1.f, 0.f));
	const FQuat HeadQ = C->GetBoneQuaternion(Bone, EBoneSpaces::WorldSpace);
	Face = HeadQ.RotateVector(Local).GetSafeNormal();
	const FVector Up = HeadQ.RotateVector(RefCS.GetRotation().UnrotateVector(FVector(0.f, 0.f, 1.f))).GetSafeNormal();
	Scale = FMath::Max(0.3f, static_cast<float>(C->GetComponentScale().Z));
	Eye = C->GetBoneLocation(Bone) + (Up * 9.f + Face * 9.f) * Scale;
	return true;
}

void LGUE3::FaceBodies(const AActor* Body, const TArray<const AActor*>& Others, FFaceBodies& Out)
{
	for (const AActor* O : Others) if (O && O != Body && !O->IsHidden()) BodyCapsules(O, Out.Others);
	BodyCapsules(Body, Out.Arms, true);
	// (the arms' capsules a little slimmer: a hand at the chin is not over the eyes)
	for (FCapsule& K : Out.Arms) K.R *= 0.8f;
}

LGUE3::FFaceSeen LGUE3::FaceSeen(const UWorld* World, const AActor* Body, const FMinimalViewInfo& POV, float Aspect, const TArray<const AActor*>& Others, float FrameX, float FrameY, const FFaceBodies* Bodies, bool bTraces)
{
	FFaceSeen F;
	float Scale = 1.f;
	if (!World || !EyePoint(Body, F.Eye, F.Face, Scale)) return F;
	const FVector L = POV.Location;
	const float Dist = FVector::Dist(L, F.Eye);
	FVector2D Sc;
	F.bIn = Project(F.Eye, L, POV.Rotation, POV.FOV, Aspect, Sc) && FMath::Abs(Sc.X) < FrameX && FMath::Abs(Sc.Y) < FrameY;
	// and the top of the head (r6: Veyr's eyes in the frame, his crown under the top letterbox bar)
	{
		FName HB;
		if (const USkeletalMeshComponent* HC = HeadPart(Body, HB); HC && !HB.IsNone())
		{
			// (the crown 30 cm over the head bone at the body's scale, a helmet's crest with it, under the bar with a margin)
			const FVector Top = HC->GetBoneLocation(HB) + FVector(0.f, 0.f, 30.f * Scale);
			FVector2D St;
			F.bTopIn = Project(Top, L, POV.Rotation, POV.FOV, Aspect, St) && FMath::Abs(St.Y) < 0.70f && FMath::Abs(St.X) < 0.98f;
		}
	}
	F.Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(F.Face, (L - F.Eye).GetSafeNormal()), -1.f, 1.f)));
	F.bToward = F.Angle <= 70.f;
	TArray<const AActor*> Ignore = Others;
	Ignore.Add(Body);
	F.bWorldClear = !bTraces || !WorldBetween(World, L, F.Eye, 0.f, Ignore);
	// (and the chest and hips: a face peering over a rock with the body behind it reads as half a man; r5's Chapter III
	// opening)
	FName HeadBone;
	if (const USkeletalMeshComponent* C = HeadPart(Body, HeadBone); bTraces && F.bWorldClear && C && C->GetBoneIndex(TEXT("spine_03")) != INDEX_NONE)
		F.bWorldClear = !WorldBetween(World, L, C->GetBoneLocation(TEXT("spine_03")), 0.f, Ignore)
			&& (C->GetBoneIndex(TEXT("pelvis")) == INDEX_NONE || !WorldBetween(World, L, C->GetBoneLocation(TEXT("pelvis")), 0.f, Ignore));
	FFaceBodies Own;
	if (!Bodies) { FaceBodies(Body, Others, Own); Bodies = &Own; }
	F.bBodiesClear = !SegmentBlocked(L, F.Eye, Bodies->Others, 10.f);
	F.bArmClear = !SegmentBlocked(L, F.Eye, Bodies->Arms, 8.f * Scale);
	// depth of field: the blur circle at the eyes, in pixels of a 1280-wide frame
	const FPostProcessSettings& PP = POV.PostProcessSettings;
	if (POV.PostProcessBlendWeight > 0.f && PP.bOverride_DepthOfFieldFocalDistance && PP.DepthOfFieldFocalDistance > 0.f)
	{
		const float Sensor = PP.bOverride_DepthOfFieldSensorWidth ? PP.DepthOfFieldSensorWidth : 24.576f;
		const float N = PP.bOverride_DepthOfFieldFstop ? FMath::Max(0.7f, PP.DepthOfFieldFstop) : 4.f;
		const float Fmm = 0.5f * Sensor / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 5.f, 170.f)) * 0.5f);
		const float S = PP.DepthOfFieldFocalDistance * 10.f, D = Dist * 10.f;
		if (S > Fmm && D > 1.f)
		{
			const float Coc = Fmm * Fmm / (N * (S - Fmm)) * FMath::Abs(D - S) / D;
			F.BlurPx = Coc / Sensor * 1280.f;
		}
	}
	F.bSharp = F.BlurPx < 6.f;
	const float VTan = FMath::Tan(FMath::DegreesToRadians(POV.FOV) * 0.5f) / FMath::Max(0.1f, Aspect);
	F.FacePx = 24.f * Scale / FMath::Max(1.f, 2.f * Dist * VTan) * 720.f;
	// (a face under 26 px of 720 is a speck: the father's key line was said by a face that small behind Arin's knees)
	// (96 px of 720, a medium close-up: the father's key lines at a 40-70 px face read as small)
	F.bBig = F.FacePx >= 96.f && Dist > 45.f;
	// the face as much of it as a player can see: chin to crown sampled down the face's surface, each point
	// projected and traced from the lens (the floor, the ice, a prop); the size is the span on screen of the visible
	// points, in pixels of 720. Round 7's nominal 24 cm passed the father's key lines with half his face sunk into the
	// floor (about 60 px visible)
	if (LGUE3::R8On())
	{
		FName HB;
		const USkeletalMeshComponent* HC = HeadPart(Body, HB);
		if (HC && !HB.IsNone())
		{
			const FReferenceSkeleton& Ref = HC->GetSkeletalMeshAsset()->GetRefSkeleton();
			const int32 HI = Ref.FindBoneIndex(HB);
			const FTransform RefCS = HI != INDEX_NONE ? FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, HI) : FTransform::Identity;
			const FQuat HeadQ = HC->GetBoneQuaternion(HB, EBoneSpaces::WorldSpace);
			const FVector Up = HeadQ.RotateVector(RefCS.GetRotation().UnrotateVector(FVector(0.f, 0.f, 1.f))).GetSafeNormal();
			const FVector Hd = HC->GetBoneLocation(HB);
			// (chin 4 cm under the head bone, crown 21 cm over it, on the face's front 9 cm out)
			const FVector Chin = Hd + (Up * -4.f + F.Face * 9.f) * Scale, Crown = Hd + (Up * 21.f + F.Face * 4.f) * Scale;
			FVector2D Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
			int32 Seen = 0;
			for (int32 K = 0; K <= 8; ++K)
			{
				const FVector P = FMath::Lerp(Chin, Crown, K / 8.f);
				FVector2D Sc2;
				if (!Project(P, L, POV.Rotation, POV.FOV, Aspect, Sc2) || FMath::Abs(Sc2.X) > 1.f || FMath::Abs(Sc2.Y) > FrameY + 0.02f) continue;
				if (bTraces && WorldBetween(World, L, P, 0.f, Ignore)) continue;
				const FVector2D Px(Sc2.X * 640.f, Sc2.Y * 360.f);
				Lo = FVector2D(FMath::Min(Lo.X, Px.X), FMath::Min(Lo.Y, Px.Y));
				Hi = FVector2D(FMath::Max(Hi.X, Px.X), FMath::Max(Hi.Y, Px.Y));
				++Seen;
			}
			F.FacePx = Seen >= 2 ? static_cast<float>((Hi - Lo).Size()) : 0.f;
			F.bBig = F.FacePx >= 96.f && Dist > 45.f;
		}
	}
	return F;
}

FString LGUE3::FFaceSeen::Why() const
{
	if (Seen()) return TEXT("seen");
	TArray<FString> W;
	if (!bIn) W.Add(TEXT("out"));
	if (bIn && !bTopIn) W.Add(TEXT("cut"));
	if (!bToward) W.Add(TEXT("away"));
	if (!bArmClear) W.Add(TEXT("arm"));
	if (!bBodiesClear) W.Add(TEXT("body"));
	if (!bWorldClear) W.Add(TEXT("world"));
	if (!bSharp) W.Add(TEXT("blur"));
	if (!bBig) W.Add(TEXT("small"));
	return FString::Join(W, TEXT("+"));
}

ULGCameraGuard::ULGCameraGuard()
{
	// (last in the list, after the shakes: the guard sees the view the player will see)
	Priority = 255;
}

ULGCameraGuard* ULGCameraGuard::Get(const UObject* WorldContext)
{
	const APlayerController* PC = WorldContext ? UGameplayStatics::GetPlayerController(WorldContext, 0) : nullptr;
	return PC && PC->PlayerCameraManager ? Cast<ULGCameraGuard>(PC->PlayerCameraManager->FindCameraModifierByClass(ULGCameraGuard::StaticClass())) : nullptr;
}

void ULGCameraGuard::Install(APlayerController* PC)
{
	if (!PC || !PC->PlayerCameraManager || PC->PlayerCameraManager->FindCameraModifierByClass(ULGCameraGuard::StaticClass())) return;
	// the control rotation's own pitch limits match the play band too
	PC->PlayerCameraManager->ViewPitchMin = LGCore::PitchMin;
	PC->PlayerCameraManager->ViewPitchMax = LGCore::PitchMax;
	if (PC->PlayerCameraManager->AddNewCameraModifier(ULGCameraGuard::StaticClass()))
	{
		UE_LOG(LogLastGod, Log, TEXT("CameraGuard: installed (lg.UE3 %d)"), LGUE3::On() ? 1 : 0);
	}
}

// the second reading of the story's 59 scenes  (LGCore/LGSceneLens.h). Each has its switch; 0: as before
static TAutoConsoleVariable<int32> CVarNothingVanishes(TEXT("lg.NothingVanishes"), 1, TEXT("1.0.50: in a scene nothing is put away for the lens once the player has seen it in the shot, the things a scene speaks of (\"stays\", the well) never, and Arin's blades only when they stand over the face the shot is of. 0: as before"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarKeyedStands(TEXT("lg.KeyedStands"), 1, TEXT("1.0.50: while nobody seen in a scene speaks, the shot keyed for it stands, and what it is taken to be of is one of the scene's own people in the picture. 0: turned to whoever stands nearest its axis, a cow too"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarSilenceLamp(TEXT("lg.SilenceLamp"), 1, TEXT("1.0.50: between two lines the talk lamp stays what it was in the line of the same shot. 0: 6 lux in every silence, a face white between its lines"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFreeViewStays(TEXT("lg.FreeViewStays"), 1, TEXT("1.0.50: a shot of nobody is lifted over a house near its lens only when the view from up there is freer. 0: lifted whatever it sees"), ECVF_Default);

#if !UE_BUILD_SHIPPING
// QA (-devCineRows=<file>; -devSceneRows=<looks.json>, a look tour without a picture, writes them beside it): tenth by tenth of
// every scene the lens keyed and shown, and whom the lamp is on
static const FString& CineRows()
{
	static const FString File = []
	{
		FString F;
		if (!FParse::Value(LGLaunch::Line(), TEXT("devCineRows="), F) && FParse::Value(LGLaunch::Line(), TEXT("devSceneRows="), F)) F = FPaths::GetPath(F) / TEXT("scene.rows");
		return F;
	}();
	return File;
}
#endif

float ULGCameraGuard::Aspect() const
{
#if !UE_BUILD_SHIPPING
	// (QA, -devCamAspect=2.16: the view of a phone for a run without a picture, which has no screen and counts as 16:9: a boss's
	// shot stands a fifth further out on a phone, among other trees; -devAspect=2.162 of the scenes' second reading asks the same)
	static const float Asked = [] { float V = 0.f; if (!FParse::Value(LGLaunch::Line(), TEXT("devCamAspect="), V)) FParse::Value(LGLaunch::Line(), TEXT("devAspect="), V); return V; }();
	if (Asked > 0.5f) return Asked;
#endif
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f && Size.Y > 1.f) return Size.X / Size.Y;
	}
	return 16.f / 9.f;
}

// a scene's darkness (the director's fades: the flames going out at Part 1's end) as a colour gain on the view; true while
// there is any. Every way out of ModifyCamera that shows a scene's picture asks here (part 12: a kept shot left before it)
static bool SceneDark(const ALGChapterDirector* D, FMinimalViewInfo& InOutPOV)
{
	if (!D || !LGUE3::R6On() || D->GetDarkness() <= 0.001f) return false;
	const float K = FMath::Clamp(1.f - D->GetDarkness(), 0.f, 1.f);
	InOutPOV.PostProcessSettings.bOverride_ColorGain = true;
	InOutPOV.PostProcessSettings.ColorGain = FVector4(K, K, K, 1.f);
	InOutPOV.PostProcessBlendWeight = 1.f;
	return true;
}

bool ULGCameraGuard::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	APlayerCameraManager* PCM = CameraOwner;
	UWorld* W = PCM ? PCM->GetWorld() : nullptr;
	if (!W) return false;
	// (QA: the still lens person_cam sets is left as set)
	if (PCM->GetViewTarget() && PCM->GetViewTarget()->ActorHasTag(TEXT("LGQAStill"))) return false;
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
	Clock += Dt;
	bR6FixFrame = false;
	ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0));
	const ALGGameMode* Mode = W->GetAuthGameMode<ALGGameMode>();
	ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
	if (!Arin || (Mode && Mode->IsMenuBackdrop())) return false;
	if (!bPropsSolid) SolidifyProps(W);
	// while the buffalo fight's own lens has the view (its film shots, the one behind him while it charges;
	// set after every rule, ALGCameraManager) the play lens is not the one drawn: nothing of its guard runs, so his head, a
	// prop or the sand he is dragged through is never hidden for it. It takes over again as after a scene
	if (const ALGDrumback* Mount = ALGDrumback::Find(W); Mount && Mount->OwnsLens() && PCM->GetViewTarget() == Arin && !Arin->IsCinematic())
	{
		SetHeadHidden(Arin, false);
		RestoreVfx();
		RestoreCine();
		ClearPlay();
		if (Key) Key->SetActorHiddenInGame(true);
		bWasCineR8 = true;
		return false;
	}
	// (LGCore/LGCamSteady.h 15): the plain play view as the view target made it, before any rule: the arm's lens with
	// its collision taken off (its unfixed end) and the arm's turn (the rig's drift and kicks ride on both)
	bGovBase = bGovMay = false;
	if (PCM->GetViewTarget() == Arin && !Arin->IsCinematic())
		if (const USpringArmComponent* GArm = Arin->GetSpringArm())
		{
			GovBaseLens = InOutPOV.Location + (GArm->GetUnfixedCameraPosition() - GArm->GetSocketLocation(USpringArmComponent::SocketName));
			GovBaseRot = InOutPOV.Rotation;
			bGovBase = true;
		}
	// (the tours' sweep, 20:9: cliffs, castle walls and barrier rocks a body walked 2-14 m into in the Rimegorge, the
	// dawn, Chapter IV and Kessa): the scene a chapter opens on, on its first frame, gives the collision-less props round it
	// a lens-only body before the pass above, which skips a prop that has a body; the scene's end takes it away again and
	// they stopped nothing for the rest of the chapter. A quarter second after any scene ends, the pass runs again
	{
		const bool bScene = D && D->InCutscene();
		if (bWasScene && !bScene) SolidAgainAt = Clock + 0.25f;
		bWasScene = bScene;
		if (SolidAgainAt >= 0.f && Clock >= SolidAgainAt && !bScene) { SolidAgainAt = -1.f; SolidifyProps(W, true); }
	}
	const bool bCine = D && D->InCutscene() && PCM->GetViewTarget() != Arin;
	// (LGCore/LGSceneLens.h, the second reading): what this frame of a scene shows, and what may have gone from it
	const FMinimalViewInfo SceneKeyed = InOutPOV;
	R36ReactOn.Reset();
	bCineCutNow = !bPictured || !D || D->FramingLine() != PicturedLine;
	ON_SCOPE_EXIT
	{
		if (D && D->InCutscene()) SceneSeen(D, SceneKeyed, InOutPOV, Dt);
		else { bPictured = false; CineNow.Reset(); CineKept.Reset(); }
	};
	// (no black bars on a scene's first frame: its camera's 16:9 lock comes off in the director's next tick)
	if (bCine && D->CleanCuts()) InOutPOV.bConstrainAspectRatio = false;
	// (the shots that return early still keep Arin's head in the air and are recorded by the scene gate)
	auto Finish = [&](bool bRet)
	{
		if (PCM->GetViewTarget() == Arin) AirFrame(Arin, D, Dt, InOutPOV);
		return bRet;
	};
	// what the guard hid for one mode comes back in the other
	if (bCine) RestoreVfx();
	else RestoreCine();
	// (LGCore/LGCamSteady.h 10): nothing of the guard's play state is kept through a scene
	if (bCine && ULGCameraRig::SteadyOn()) ClearPlay();
	// Sequencer can interpolate one frame between two keyed cameras, or
	// return the play camera one frame before the director ends the shot.
	// Keep the last lens until the new line owns the cut. The slow push
	// within either shot is still sampled directly from the sequence.
	// part 12: a shot the scene keeps ("keepShots"): as the sequence sets it, no repair, no grammar, no hold of another line's
	// lens. (A frame between two cameras, or with the play camera back a frame early, shows the last one. In the first tenth
	// of a second a jump is the cut itself)
	if (const int32 Keep = D && D->InCutscene() ? D->KeptShot() : INDEX_NONE; Keep != INDEX_NONE && (bCine || LastKept != INDEX_NONE))
	{
		if (Keep != LastKept) KeptAt = Clock;
		SetHeadHidden(Arin, false);
		bWasCine = true;
		R36ShotText.Empty();
		R36ReactLeft = 0.f;
		R36HoldLeft = 0.f;
		if (HeldLensFov > 0.f && (!bCine || (Clock - KeptAt > 0.1 && FVector::Dist(InOutPOV.Location, LastKeyLoc) > 40.f)))
		{
			InOutPOV.Location = LastKeyLoc;
			InOutPOV.Rotation = LastKeyRot;
			InOutPOV.FOV = HeldLensFov;
		}
		LastKept = Keep;
		LastKeyLoc = InOutPOV.Location;
		LastKeyRot = InOutPOV.Rotation;
		HeldLensFov = InOutPOV.FOV;
		// (its line's lamp where it asks for one, and none where it does not: the last shot's stood on beside another man's ear, and in a
		// silent shot after the last line, set for somebody far off, it burnt whoever stood near)
		if (const FLGLine* Said = D->KeptLine(Keep); Said && Said->KeyLux > 0.f) KeptLamp(Arin, Said, InOutPOV, Dt);
		else if (Key) Key->SetActorHiddenInGame(true);
		if (SceneDark(D, InOutPOV) && Key) Key->SetActorHiddenInGame(true);
		return true;
	}
	LastKept = INDEX_NONE;
	if (HeldLensFov > 0.f && D && D->InCutscene())
	{
		const FLGLine* Shot = D->FramingLine();
		if (Shot && (Shot->bKeyed || Shot->bWide) && D->GetCutName() + TEXT("|") + Shot->Text == R36KeyedText
			&& (!bCine || (FVector::Dist(InOutPOV.Location, LastKeyLoc) > 40.f && LGCore::SceneLens::BetweenShots(HeldCutS))))
		{
			// (for that one step only. It held as long as the line stood, so a cut the scene itself makes under or after
			// a kept line, the listener's face, was never seen)
			if (bCine) HeldCutS += Dt;
			InOutPOV.Location = LastKeyLoc;
			InOutPOV.Rotation = LastKeyRot;
			InOutPOV.FOV = HeldLensFov;
			return true;
		}
	}
	HeldLensFov = 0.f;
	HeldCutS = 0.f;
	// (Veyr's last intro line played on for up to 5 s after the sequence handed the view back to Arin: the line
	// over the high play camera. The grammar's shot of that line holds until the line ends)
	// (and the father's "Take the blade" line, spoken after the sequence's last shot, played over the play camera behind
	// both men: a spoken line with its speaker's body in a scene gets the grammar's shot whoever owns the view)
	if (!bCine && D && D->InCutscene() && ALGEnemy::R36Combat())
		if (const FLGLine* HL = D->FramingLine(); HL && LGUE3::SpeakerBody(W, HL->Speaker))
		{
			SetHeadHidden(Arin, false);
			const FMinimalViewInfo Before = InOutPOV;
			if (R36SpeakerShot(Arin, D, Dt, InOutPOV)) { R36FaceLog(D, W, Dt, Before, InOutPOV); return Finish(true); }
		}
	// (the shot grammar's last rule: a boss's first meeting shows its signature move (ALGEnemy::TickSignature): a
	// low three-quarter wide on the whole body, a slow push-in over the 3 s, the strike on the frame's lower third)
	if (ALGEnemy::R37Scenes() && R37SignatureShot(Arin, Dt, InOutPOV)) return Finish(true);
	// (the raid's narration, "(line)", plays over the play camera, not a sequence; on the phone that camera sat
	// knee-high behind Arin and the line ran over his legs. A narrator's line over a play view that close without his
	// head gets the narration's medium shot)
	if (!bCine && D && D->InCutscene() && ALGEnemy::R37Scenes())
		if (const FLGLine* NL = D->CurrentLine(); NL && NL->Speaker.IsEmpty() && !KeepsOwnShot(NL, nullptr) && R37NarrationShot(Arin, NL->Text, InOutPOV)) return Finish(true);
	if (bCine)
	{
		// (Chapter One's ending, the shot in which the fire speaks: on the fire. Before every rule, as if it were keyed so)
		ULGLivingFire::AimEnding(D->GetCutName(), InOutPOV);
		// (and a shot its scene's data raises stands there for every rule, as if it were keyed there)
		D->RaiseShot(InOutPOV);
		SetHeadHidden(Arin, false);
		bActive = false;
		Swing = Raise = WantSwing = WantRaise = 0.f;
		const FMinimalViewInfo KeyedIn = InOutPOV;
		// (the drum yard's one light on the speaker's face, whichever rule makes the shot)
		auto YardKey = [&](const FLGLine* L)
		{
			const AActor* S = L && InDrumyard(W) ? LGUE3::SpeakerBody(W, L->Speaker) : nullptr;
			FVector SH, SC;
			float SHt = 180.f;
			if (S && LGUE3::BodyPoints(S, SH, SC, SHt)) KeyLight(S, SH, InOutPOV, Dt);
		};
		// (a scene that opens on a keyed shot opens on that shot, not on it as the old rules would turn it until its line begins)
		if (const FLGLine* OL = D->OpeningLine())
		{
			bWasCine = true;
			LastKeyLoc = InOutPOV.Location;
			LastKeyRot = InOutPOV.Rotation;
			// (the lamp its line asks for is there before the first word: it came on with it)
			if (CVarSilenceLamp.GetValueOnGameThread() != 0) KeptLamp(Arin, OL, InOutPOV, Dt);
			YardKey(OL);
			return true;
		}
		// (a line marked "keyed" whose sequence shot shows the speaker's face keeps that shot as keyed for the whole
		// line, no repair and no grammar: LS_B2C1_DrumFree's "(line)" on Arin and the beast)
		if (ALGEnemy::R36Combat() && KeyedLineHolds(D, InOutPOV))
		{
			bWasCine = true;
			LastKeyLoc = InOutPOV.Location;
			LastKeyRot = InOutPOV.Rotation;
			HeldLensFov = InOutPOV.FOV;
			R36ShotText.Empty();
			R36ReactLeft = 0.f;
			R36HoldLeft = 0.f;
			// The close-up's fill can be beside Arin's ear after the cut. Keep
			// the yard's own lighting on the two authored release shots.
			if (Key) Key->SetActorHiddenInGame(true);
			// (SK-15: but a line may ask for it: a face the set leaves dark)
			KeptLamp(Arin, D->FramingLine(), InOutPOV, Dt);
			R36FaceLog(D, W, Dt, KeyedIn, InOutPOV);
			// (but in the drum yard a kept shot has the scenes' light on its speaker's face too, set for this lens. Without
			// it the old woman's scarf was khaki and her shawl dark red in her first line, cream and orange in her last one, on
			// the same sand: two women)
			YardKey(D->FramingLine());
			return true;
		}
		Cine(Arin, D, Dt, InOutPOV);
		const FMinimalViewInfo BeforeGrammar = InOutPOV;
		R36SpeakerShot(Arin, D, Dt, InOutPOV);
		// (the look at the listener after a line has the lamp of his own lines, from where that look is taken; it stood by
		// the lens of the sequence's shot, on whoever was in that)
		if (const AActor* Ls = R36ReactOn.Get(); Ls && CVarSilenceLamp.GetValueOnGameThread() != 0)
		{
			FVector LH, LC;
			float LHt = 180.f;
			if (LGUE3::BodyPoints(Ls, LH, LC, LHt)) KeyLight(Ls, LH, InOutPOV, Dt);
		}
		// face check: every line with a speaker, 0.4 s in,
		// the speaker's head projected through the view the old rules gave and through the shot grammar's view: on the
		// screen inside the letterbox, the head-to-chest span at least 25% of the frame's height, nothing between the lens
		// and the face; logged as "FaceCheck" with a running pass rate
		R36FaceLog(D, W, Dt, BeforeGrammar, InOutPOV);
		// (-devCamFrameLog, or Saved/CamFrameLog.on on a phone): every scene frame, the sequence's keyed view
		// against the view after the guard (which code moved it shows as the difference), the line and its speaker
		{
			static const bool bFrameLog = FParse::Param(LGLaunch::Line(), TEXT("devCamFrameLog")) || FPaths::FileExists(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CamFrameLog.on")));
			if (bFrameLog)
			{
				const FLGLine* L = D->CurrentLine();
				UE_LOG(LogLastGod, Log, TEXT("CamFrame t %.3f line '%s' (%s) keyed %s %s fov %.0f -> final %s %s fov %.0f aspect %.2f"), Clock,
					L ? *L->Text.Left(24) : TEXT("-"), L ? *L->Speaker : TEXT("-"), *KeyedIn.Location.ToCompactString(), *KeyedIn.Rotation.ToCompactString(), KeyedIn.FOV,
					*InOutPOV.Location.ToCompactString(), *InOutPOV.Rotation.ToCompactString(), InOutPOV.FOV, Aspect());
			}
		}
		// a speaker of a man's size within 9 m has headroom:
		// the eyes a third of the way down the letterboxed frame, the view tilted at most 14 degrees to put them there
		// (the face shots had the head at the frame's middle or under it, the sky above). No roll in any scene.
		if (const FLGLine* Ln = D->FramingLine())
			if (AActor* Sp = LGUE3::SpeakerBody(W, Ln->Speaker))
			{
				FVector SH, SC;
				float SHt = 180.f;
				FVector2D S;
				// (not a speaker lying down, eyes under 80 cm over his body's root: the father dying in the snow;
				// tilting down to lift his eyes looked down on him)
				if (LGUE3::BodyPoints(Sp, SH, SC, SHt) && SHt < 400.f && SH.Z - Sp->GetActorLocation().Z > 80.f && FVector::Dist(SH, InOutPOV.Location) < 900.f
					&& LGUE3::Project(SH, InOutPOV.Location, InOutPOV.Rotation, InOutPOV.FOV, Aspect(), S) && FMath::Abs(S.X) < 0.9f && S.Y > -0.66f)
				{
					const float TanV = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(InOutPOV.FOV, 5.f, 170.f)) * 0.5f) / FMath::Max(0.1f, Aspect());
					if (const float Tilt = LGCore::HeadroomTilt(static_cast<float>(S.Y), TanV); Tilt > 0.f)
					{
						InOutPOV.Rotation.Pitch -= Tilt;
						bR6FixFrame = true;
					}
				}
			}
		if (!LGUE3::GSceneRollAllowed) InOutPOV.Rotation.Roll = 0.f;
	}
	else
	{
		if (bWasCine)
		{
			bWasCine = false;
			if (Key) Key->SetActorHiddenInGame(true);
			// (a scene played in two halves keeps its name: nothing of the first half's last line, neither the look at
			// the listener nor the held shot, is left for the second to open on)
			if (!D || !D->InCutscene())
			{
				R36ReactLeft = R36HoldLeft = 0.f;
				R36ShotText.Empty();
			}
		}
		if (PCM->GetViewTarget() == Arin && !Arin->IsCinematic()) Play(Arin, Dt, InOutPOV);
		else
		{
			SetHeadHidden(Arin, false);
			bActive = false;
			// (LGCore/LGCamSteady.h 10): nor through a blend to or from one (the sthan: a raise and a turn of 16-20
			// degrees left here came back whole in one frame at the next urgent step, 16 s later)
			if (ULGCameraRig::SteadyOn()) ClearPlay();
		}
		// the lens never inside Arin, the hand-off from a scene included (r7: the first play frame after
		// LS_C3_Wood had the lens 31 cm from his head, a red-orange frame of his own mesh): back to the arm's swept end
		if (LGUE3::R8On() && PCM->GetViewTarget() == Arin)
		{
			SincePlay = bWasCineR8 ? 0.f : SincePlay + Dt;
			// (the first quarter second after a scene: always the arm's own swept end, whatever the rig's lag left)
			const bool bHandOff = SincePlay < 0.25f;
			FVector H, C;
			float Ht = 180.f;
			LGUE3::BodyPoints(Arin, H, C, Ht);
			const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
			const FVector Lf = InOutPOV.Location, At = Arin->GetActorLocation();
			const bool bIn = FVector::Dist(Lf, H) < 70.f || (Cap && FVector::Dist2D(Lf, At) < Cap->GetScaledCapsuleRadius() + 10.f && FMath::Abs(Lf.Z - At.Z) < Cap->GetScaledCapsuleHalfHeight() + 20.f);
			if (bIn || bHandOff)
				if (const USpringArmComponent* Arm = Arin->GetSpringArm())
				{
					// (LGCore/LGCamSteady.h 10): in steady play, past a scene's hand-off, a lens pulled out of him goes back
					// along the view's own line and the view keeps its turn (put on the player's look instead, the view jumped 16-17
					// degrees off the guard's raise for a few frames and back: 9 of the b16 ch2 run's pops, standing at a wall)
					const bool bKeepTurn = ULGCameraRig::SteadyOn() && !bHandOff;
					const FRotator Ctrl = bKeepTurn ? FRotator(InOutPOV.Rotation.Pitch, InOutPOV.Rotation.Yaw, 0.f) : Arin->GetControlRotation();
					const FVector Root = Arm->GetComponentLocation() + Arm->TargetOffset;
					const FVector End = Root - Ctrl.Vector() * FMath::Max(Arm->TargetArmLength, 200.f) + FRotationMatrix(Ctrl).TransformVector(Arm->SocketOffset);
					FCollisionQueryParams Q(SCENE_QUERY_STAT(LGCamR8Out), false, Arin);
					FHitResult Hit;
					FVector Lens = End;
					if (LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 15.f, Q) && !Hit.bStartPenetrating) Lens = Root + (End - Root) * FMath::Max(0.35f, Hit.Time);
					InOutPOV.Location = Lens;
					if (!bKeepTurn) InOutPOV.Rotation = FRotator(Ctrl.Pitch, Ctrl.Yaw, 0.f);
					bR6FixFrame = true;
				}
			if (!Arin->IsCinematic()) BrandLens(Arin, Dt, InOutPOV);
		}
		// a line spoken to Arin in play frames the two of them, over his shoulder (TalkFrame)
		if (PCM->GetViewTarget() == Arin && !Arin->IsCinematic())
		{
			const FMinimalViewInfo BeforeTalk = InOutPOV;
			// (the face check and the scene gate's record once the framing has settled; through the before shot too)
			if (TalkFrame(Arin, D, Dt, InOutPOV) > 0.9f || !AuditPending.IsEmpty() || LGUE3::GSceneFramingHeld) R36FaceLog(D, W, Dt, BeforeTalk, InOutPOV);
			// (LGCore/LGCamSteady.h 20): the lens round a solid thing that covers him or that it stands in, over the view
			// every rule above made; the band's clamp, the Drumback's own framing and the wall rules still come after
			SolidLens(Arin, Dt, InOutPOV);
		}
	}
	bWasCineR8 = bCine;
	if (SceneDark(D, InOutPOV) && Key) Key->SetActorHiddenInGame(true);
	// the guard's raised lens over a boss and
	// the giant framing turned the FINAL view past the rig's clamp. In play the final view's pitch is held to the same
	// band every frame, after every modifier; when that lowers a raised lens, the lens slides back along the new view so
	// Arin stays at its centre (pulled back, not raised)
	if (!Arin->IsCinematic() && PCM && PCM->GetViewTarget() == Arin)
	{
		// (EYE's own band while it is held or easing back)
		const float Was = FRotator::NormalizeAxis(InOutPOV.Rotation.Pitch), Want = ULGCameraRig::ClampPlayPitch(Was, Arin->IsFreeLooking());
		// lg.CamSteady (CS::TurnAbout): the clamped view turns about his chest by the clamp's own angle (his place on
		// the screen and the shoulder kept: nothing jumps the frame the pitch crosses the band's edge) and eases onto the
		// line through his chest while the clamp holds (round 26's look), off it the same way after; the focus eased
		// through a step with the pivot
		namespace CS = LGCore::CamSteady;
		const bool bSteady = ULGCameraRig::SteadyOn();
		const float StepZ = bSteady && Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f;
		if (!FMath::IsNearlyEqual(Was, Want, 0.01f))
		{
			const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + StepZ);
			const float Dist = FMath::Max(150.f, static_cast<float>(FVector::Dist(InOutPOV.Location, Focus)));
			InOutPOV.Rotation.Pitch = Want;
			if (bSteady)
			{
				BandHold = CS::Mix(BandHold, true, false, CS::ClampHoldS, CS::ClampHoldS, Dt);
				const CS::V3 Turned = CS::TurnAbout(V3Of(InOutPOV.Location), V3Of(Focus), InOutPOV.Rotation.Yaw, Was, Want, 150.0, 100000.0);
				InOutPOV.Location = FOf(CS::Lerp(Turned, CS::OnLine(V3Of(Focus), InOutPOV.Rotation.Yaw, Want, Dist), BandHold));
			}
			else InOutPOV.Location = Focus - InOutPOV.Rotation.Vector() * Dist;
			++PitchClamps;
		}
		else if (bSteady && BandHold > 0.f)
		{
			BandHold = CS::Mix(BandHold, false, false, CS::ClampHoldS, CS::ClampHoldS, Dt);
			const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + StepZ);
			const float Dist = FMath::Max(150.f, static_cast<float>(FVector::Dist(InOutPOV.Location, Focus)));
			InOutPOV.Location = FOf(CS::Lerp(V3Of(InOutPOV.Location), CS::OnLine(V3Of(Focus), InOutPOV.Rotation.Yaw, Was, Dist), BandHold));
		}
		if (!bSteady) BandHold = 0.f;
	}
	if (!Arin->IsCinematic() && PCM && PCM->GetViewTarget() == Arin)
	{
		FadeNearLens(W, Arin, InOutPOV, Dt);
	}
	if (KeyWarmLeft > 0.f)
	{
		FVector WH, WC;
		float WHt = 180.f;
		LGUE3::BodyPoints(Arin, WH, WC, WHt);
		if (!bCine) KeyLight(Arin, WH, InOutPOV, Dt);
		KeyWarmLeft -= FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
		if (KeyWarmLeft <= 0.f && Key && !bCine) Key->SetActorHiddenInGame(true);
	}
	// QA (-devCamQA): the final view once a second: its pitch, the control pitch, the view target, the lens
	// height over Arin, a scene or not
	{
		static const bool bQA = FParse::Param(LGLaunch::Line(), TEXT("devCamQA"));
		static double Next = 0.0;
		if (bQA && Clock >= Next)
		{
			Next = Clock + 1.0;
			const AActor* VT = PCM ? PCM->GetViewTarget() : nullptr;
			UE_LOG(LogLastGod, Log, TEXT("CamQA: view pitch %.1f control %.1f lens +%.0f cm over Arin, %.0f cm away, target %s, cine %d, clamps %d"),
				FRotator::NormalizeAxis(InOutPOV.Rotation.Pitch), FRotator::NormalizeAxis(Arin->GetControlRotation().Pitch), InOutPOV.Location.Z - Arin->GetActorLocation().Z,
				FVector::Dist(InOutPOV.Location, Arin->GetActorLocation()), VT ? *VT->GetName() : TEXT("none"), Arin->IsCinematic() ? 1 : 0, PitchClamps);
		}
	}
	// (LGCore::Stage): Arin's head in the frame through every airborne moment, and the scene gate's records of it and
	// of each scene's first frame (QA runs only)
	if (PCM->GetViewTarget() == Arin) AirFrame(Arin, D, Dt, InOutPOV);
	// (low-end phones): the frame notes (lens traces, effect scans, framing boxes) are for the QA runs that read them
	// (the chapter bot's camera report); a player's Shipping build no longer measures every frame
	static const bool bMeasure = !UE_BUILD_SHIPPING || ULGTutorialSubsystem::IsAutomatedRun();
	if (bMeasure) Measure(Arin, D, Dt, InOutPOV);
	return false;
}

// ---------------------------------------------------------------- play
void ULGCameraGuard::Play(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	USpringArmComponent* Arm = Arin->GetSpringArm();
	ProbeWhy = 0;
	bPassFrame = false;
	if (!LGUE3::On() || !Arm)
	{
		SetHeadHidden(Arin, false);
		return;
	}
	namespace CS = LGCore::CamSteady;
	// (LGCore/LGCamSteady.h 14): what the guard decides here does not see the see-through props
	const FSeeSkip SeeScope(true);
	FVector Head, Chest;
	float Height = 190.f;
	LGUE3::BodyPoints(Arin, Head, Chest, Height);
	const FVector Root = Arm->GetComponentLocation() + Arm->TargetOffset;
	// (LGCore/LGCamSteady.h 17; b31 ch3 848.736 s: 19.5 degrees and 301 cm in one frame, 14 frames after a retry at the
	// Thornwarden's arena): his pivot moved TeleportCm since the last play frame. A giant's framing left from a fight whose
	// giant the respawn took away is let go on this frame, before the respawn rule below asks whether the framing is on
	const bool bRespawn = LGUE3::RetryCutOn() && bPlayPivot && CS::PivotJumped(Root.X - PlayPivot.X, Root.Y - PlayPivot.Y, Root.Z - PlayPivot.Z);
	// a giant's fight framed from Arin's side of it (GiantFraming); the arm's search below stands down for it
	const bool bGiantFrame = LGUE3::R7On() && GiantFraming(Arin, Dt, POV, bRespawn);
	const FRotator Ctrl = Arin->GetControlRotation();
	const FVector Sock = Arm->SocketOffset;
	const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
	const float CapR = Cap ? Cap->GetScaledCapsuleRadius() : 38.f, CapH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f;
	// a view the player tilted up (the look-up lens, LGCore::FreeLook::LookUp) or holds with EYE is the player's: the
	// guard keeps the lens out of the world and out of him by moving it along the arm only (and, if there is no room behind
	// him at all, round him), never by lowering the view, nudging it or lifting a low lens: those undid every look up
	const bool bEyeOn = ULGCameraRig::LookUpOn() && Arin->IsFreeLooking();
	const bool bOwnView = ULGCameraRig::LookUpOn() && (bEyeOn || (Arin->GetCameraRig() && Arin->GetCameraRig()->GetLookUpShare() > 0.02f));
	auto Band = [&](float P) { return ULGCameraRig::ClampPlayPitch(P, bEyeOn); };
	// (the look-up arm is short on purpose: the guard's tries use it as it is)
	const float ArmLen = bOwnView ? FMath::Max(Arm->TargetArmLength, 60.f) : FMath::Max(Arm->TargetArmLength, 160.f);

	// a live boss in the fight: a view where it covers Arin is blocked too
	const ALGEnemy* Boss = nullptr;
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
		if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 4000.f) { Boss = *It; break; }
	auto BossCovers = [&](const FVector& Lens)
	{
		if (!Boss) return false;
		const float R = Boss->GetBodyRadius() * 100.f * 0.85f;
		const FVector Bottom(Boss->GetActorLocation().X, Boss->GetActorLocation().Y, Boss->GetFeetZ() + R);
		const FVector Top(Bottom.X, Bottom.Y, FMath::Max(Bottom.Z, Boss->GetFeetZ() + Boss->GetBodyHeight() * 100.f - R));
		// his head and his chest both behind it
		return SegmentHitsCapsule(Lens, Head, Bottom, Top, R) && SegmentHitsCapsule(Lens, Chest, Bottom, Top, R);
	};
	// one try: the arm turned by (yaw, raise), swept from its root on the camera channel and through visible geometry
	FCollisionQueryParams QC(SCENE_QUERY_STAT(LGCamGuardArm), false, Arin);
	// (whether the last try's lens was put on a rock's outside, swept back in from the arm's end)
	bool bTryBack = false;
	auto Try = [&](float Yaw, float Up, FVector& OutLens)
	{
		bTryBack = false;
		const FRotator R(Band(static_cast<float>(FRotator::NormalizeAxis(Ctrl.Pitch)) - Up), Ctrl.Yaw + Yaw, 0.f);
		const FVector End = Root - R.Vector() * ArmLen + FRotationMatrix(R).TransformVector(Sock * FVector(1.f, 0.8f, 1.f));
		float T = 1.f;
		FHitResult Hit;
		if (LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 18.f, QC)) T = Hit.bStartPenetrating ? 0.f : Hit.Time;
		if (WorldBetween(W, Root, End, 10.f, { Arin }, &Hit)) T = FMath::Min(T, Hit.bStartPenetrating ? 0.f : Hit.Time);
		OutLens = Root + (End - Root) * FMath::Max(0.f, T - 6.f / FMath::Max(1.f, ArmLen));
		// (Arin pressed into a rock: the arm starts inside it and every sweep stops at once; then the lens stands on the
		// rock's outside, swept back in from the arm's end, rather than inside it with him)
		if (T <= 0.f)
		{
			FHitResult Back;
			if (LGUE3::SweepLens(W, Back, End, Root, ECC_Camera, 18.f, QC) && !Back.bStartPenetrating && Back.Time > 0.f)
				OutLens = End + (Root - End) * FMath::Max(0.f, Back.Time - 0.02f);
			else OutLens = End;
			bTryBack = true;
		}
		return FVector::Dist(OutLens, Head);
	};
	// (LGCore/LGCamSteady.h 10): the guard's lens along its own line comes in at once and goes out over ArmOutS (its
	// sweep's hit was taken whole each frame); a lens on a rock's outside is taken as it is
	auto GuardOut = [&](const FVector& In)
	{
		const FVector Off = In - Root;
		const float Now = static_cast<float>(Off.Size());
		if (bTryBack || Now < 1.f)
		{
			GuardReach = Now;
			return In;
		}
		GuardReach = CS::Reach(GuardReach, Now, Dt);
		return GuardReach < Now - 0.5f ? Root + Off / Now * GuardReach : In;
	};

	// the boss as its own body's capsules (arms, legs, torso), and Arin as five skeleton points: a view that
	// leaves under 60% of them seen is covered (r5's one capsule round the boss's middle missed his arms: Arin hidden
	// behind the Thornwarden in 69 of 80 two-second samples)
	const bool bR6 = LGUE3::R6On();
	const bool bR7 = LGUE3::R7On();
	if (!bPropsSolid) SolidifyProps(W);
	TArray<LGUE3::FCapsule> BossCaps;
	// (the giant's capsules a size up: his armour and the flames on him hid Arin where r6's slimmer ones did not)
	if (bR6 && Boss) LGUE3::BodyCapsules(Boss, BossCaps, false, Boss->IsGiant() ? (bR7 ? 1.35f : 1.15f) : 1.f);
	auto SeenFrac = [&](const FVector& Lens, const FRotator& Rot) { return LGUE3::ArinSeen(W, Arin, Lens, Rot, POV.FOV, Aspect(), BossCaps, 0.98f, 0.98f, true).Frac(); };
	// smoke and fire between the lens and Arin are hidden while they are (the Thornwarden's flames and bursts),
	// and so is collision-less scenery he has walked into or behind (a snow mound in the Drowned fight hid him for 20 s:
	// he walks through it, the lens cannot)
	if (bR7)
	{
		HideVfx(W, Arin, POV.Location, Head, Chest, Dt);
		// (a lamp or a rope between the lens and him is still hidden as before)
		const FSeeSkip CountSee(false);
		HideProps(W, Arin, POV.Location, Head, Chest, Dt);
	}
	// lg.CamSteady (LGCore/LGCamSteady.h): the arm's lens comes back out slowly once an occluder has passed (it came
	// in at once and went out at once: a pillar or a lamp behind him jumped the view forward and back); the guard's near
	// test below reads the arm's own lens, so an easing lens never counts as a near one
	const bool bSteady = ULGCameraRig::SteadyOn();
	const float RigStepZ = bSteady && Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f;
	// (LGCore/LGCamSteady.h 10): his pivot moved TeleportCm in a frame (a respawn): nothing of the play state kept, the
	// spring arm's lag let go, and this frame's lens the arm's own end, swept as the engine sweeps it (it flew in from where
	// he died, 11 m in 0.1 s)
	// (not with a boss in the fight or the giant framing on: a boss's blows and grabs move him 1.7-2.6 m in a frame, 16 times
	// in the b16 ch2 run's Drowned fight and 5 in ch1's, and clearing there would drop a guard's view in one frame, cut the
	// arm's lag and put the lens on the arm's end over the giant framing's for a frame; in a boss fight the guard takes every
	// bad view at once anyway)
	bool bJumped = false;
	if (bSteady)
	{
		if (bPlayPivot && !Boss && !bGiantFrame && CS::PivotJumped(Root.X - PlayPivot.X, Root.Y - PlayPivot.Y, Root.Z - PlayPivot.Z))
		{
			bJumped = true;
			ClearPlay();
			Arm->PreviousDesiredLoc = Root;
			Arm->PreviousArmOrigin = Root;
			const FVector End = Root - Ctrl.Vector() * Arm->TargetArmLength + FRotationMatrix(Ctrl).TransformVector(Sock);
			FCollisionQueryParams QJ(SCENE_QUERY_STAT(LGCamRespawnArm), false, Arin);
			FHitResult Hit;
			POV.Location = LGUE3::SweepLens(W, Hit, Root, End, Arm->ProbeChannel, Arm->ProbeSize, QJ) && Hit.bBlockingHit ? Hit.Location : End;
		}
		PlayPivot = Root;
		bPlayPivot = true;
	}
	else bPlayPivot = false;
	// (LGCore/LGCamSteady.h 14): the engine's arm stopped by a see-through prop (a lamp's hidden box, a porch column,
	// the tulsi) is taken out past it, to the first real thing on its line or to its own end (the arm's probe is the engine's
	// own sweep: it cannot be told to pass them; not on a respawn's frame: the arm's own ends are still where he died)
	FVector ArmSock = Arm->GetSocketLocation(USpringArmComponent::SocketName);
	bSeeFrame = bArmSeeClear = false;
	if (bSteady && LGUE3::SeeOn() && !bGiantFrame && !bJumped && Arm->IsCollisionFixApplied())
	{
		const FVector Want = Arm->GetUnfixedCameraPosition();
		FCollisionQueryParams QA(SCENE_QUERY_STAT(LGCamSeeArm), false, Arin);
		FHitResult Hit;
		const bool bReal = LGUE3::SweepLens(W, Hit, Root, Want, Arm->ProbeChannel, Arm->ProbeSize, QA) && Hit.bBlockingHit;
		const FVector Out = bReal ? FVector(Hit.Location) : Want;
		if (FVector::DistSquared(Out, Root) > FVector::DistSquared(ArmSock, Root) + 1.f)
		{
			POV.Location += Out - ArmSock;
			ArmSock = Out;
			bSeeFrame = true;
			bArmSeeClear = !bReal;
		}
	}
	const FVector ArmLens = POV.Location;
	// (LGCore/LGCamSteady.h 19): how long since something real had the arm pulled in (the probe's A)
	ArmPullAgo = CS::ArmAgo(ArmPullAgo, Arm->IsCollisionFixApplied() && !bArmSeeClear, Dt);
	if (bSteady && !bOwnView && !bGiantFrame) SteadyArm(Arm, Root, ArmSock, Dt, POV);
	else ArmReach = -1.f;
	// is the view the arm made fine? (far enough from his head, nothing between his head and it, the boss not over him)
	const FVector L = POV.Location;
	const float HeadDist = FVector::Dist(bSteady ? ArmLens : L, Head);
	bool bBehind = false, bBuried = false;
	if (bSteady && !Boss)
	{
		// (lg.CamSteady, no boss: his head and his chest both hidden, from either end of the line, or the lens in a
		// mesh; a bell rope or a post across the line to his head alone hides nothing a player misses)
		bBuried = bR7 && LensInside(W, L, { Arin }) != nullptr;
		bBehind = ((WorldBetween(W, Head, L, 0.f, { Arin }) || WorldBetween(W, L, Head, 0.f, { Arin })) && (WorldBetween(W, Chest, L, 0.f, { Arin }) || WorldBetween(W, L, Chest, 0.f, { Arin }))) || bBuried;
	}
	else
	{
		bBehind = WorldBetween(W, Head, L, 0.f, { Arin });
		// (and seen from the lens's side: a snow slab's face toward the lens hid Arin for 5.5 s of the Rimegorge
		// ambush while the trace from his head out to the lens passed its back; and a lens buried in a mesh)
		if (bR7 && !bBehind) bBehind = (WorldBetween(W, L, Head, 0.f, { Arin }) && WorldBetween(W, L, Chest, 0.f, { Arin })) || LensInside(W, L, { Arin }) != nullptr;
	}
	bool bCovered = !bOwnView && (bR6 ? (Boss ? SeenFrac(L, POV.Rotation) < (bR7 ? 0.75f : 0.6f) : (bR7 && SeenFrac(L, POV.Rotation) < 0.4f)) : BossCovers(L));
	// (a look-up's lens stands low and near on purpose: only a lens behind something or inside his capsule is bad there)
	const bool bLensInBody = FVector::Dist2D(L, Arin->GetActorLocation()) < CapR + 10.f && FMath::Abs(L.Z - Arin->GetActorLocation().Z) < CapH + 20.f;
	// (LGCore/LGCamSteady.h 9): the level answer. In steady play (no boss, not his own look-up, not the giant framing)
	// a lens buried in a mesh, crowded by two meshes or more, or with his head and his chest both hidden comes in along the
	// arm's own line to the first clear place no nearer his chest than the camera manager's floor nor his head than 150 cm,
	// the view's turn kept; held while the arm's own lens is still bad, let out once it is fine. The guard's tests then read
	// that lens, so it is left alone when the place is clear
	const bool bLevelPlay = bSteady && !Boss && !bOwnView && !bGiantFrame;
	// (LGCore/LGCamSteady.h 15: the views the governor may hold are these)
	bGovMay = bLevelPlay;
	// (LGCore/LGCamSteady.h 19): the arm's passing thing: the level answer's play, no foe within the rig's fight range,
	// the arm pulled in by something real now or within PassArmS. There a reason must hold PassAfterS before the low-lens rule
	// or the nudge tilts the view, and a lens near his head is not urgent
	const bool bCalm = LGUE3::PassOn() && CS::PassCalm(bLevelPlay, Arin->IsInCombat(Arin->GetCameraRig() ? Arin->GetCameraRig()->CombatRange : 900.f), ArmPullAgo);
	const bool bClutter = bLevelPlay && !bLensInBody && LensClutter(W, L, 35.f, { Arin }) >= 2;
	ProbeHeadCm = HeadDist;
	ProbeWhy = (HeadDist < 150.f ? CS::WhyNear : 0) | (bBehind ? CS::WhyBehind : 0) | (bBuried ? CS::WhyBuried : 0) | (bCovered ? CS::WhyCovered : 0) | (bLensInBody ? CS::WhyInBody : 0)
		| (Boss ? CS::WhyBoss : 0) | (HeadDist < CS::UrgentHeadCm ? CS::WhyHeadNear : 0) | (bClutter ? CS::WhyClutter : 0);
	if (bLevelPlay && !bLensInBody)
	{
		const FVector Line = L - Root;
		const float R0 = static_cast<float>(Line.Size());
		if (R0 > 1.f && (bBehind || bBuried || bClutter || Level.Reach >= 0.f))
		{
			const FVector Dir = Line / R0;
			const FVector PF = Root - (Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + RigStepZ)), PH = Root - Head;
			const float MinReach = FMath::Max(CS::ReachAtDistance(PF.X, PF.Y, PF.Z, Dir.X, Dir.Y, Dir.Z, CS::LevelMinFocusCm), CS::ReachAtDistance(PH.X, PH.Y, PH.Z, Dir.X, Dir.Y, Dir.Z, 150.0));
			auto Hid = [&](const FVector& A, const FVector& B) { return WorldBetween(W, A, B, 0.f, { Arin }) || WorldBetween(W, B, A, 0.f, { Arin }); };
			auto LevelOk = [&](const FVector& P)
			{
				return !LensInside(W, P, { Arin }) && !LensInWall(W, P, Arin) && LensClutter(W, P, 35.f, { Arin }) < 2 && !(Hid(Head, P) && Hid(Chest, P));
			};
			if (bBehind || bBuried || bClutter)
			{
				float Found = -1.f;
				// (the place held last frame first, while it still works: no flicking between two)
				if (Level.Reach >= MinReach && Level.Reach < R0 - 1.f && LevelOk(Root + Dir * Level.Reach)) Found = Level.Reach;
				else
				{
					float Tries[CS::LevelMaxTries];
					const int32 N = CS::LevelTries(R0, MinReach, Tries);
					for (int32 K = 0; K < N && Found < 0.f; ++K)
						if (LevelOk(Root + Dir * Tries[K])) Found = Tries[K];
				}
				Level.Reach = Found;
			}
			else Level.Reach = CS::LevelOut(Level.Reach, R0, Dt);
			if (Level.Reach >= 0.f)
			{
				POV.Location = Root + Dir * Level.Reach;
				bBehind = bBuried = false;
				bCovered = bR6 && bR7 && SeenFrac(POV.Location, POV.Rotation) < 0.4f;
				ProbeWhy |= CS::WhyLevel;
				++LevelFixes;
			}
		}
		else Level.Reach = -1.f;
	}
	else Level = CS::FLevel();
	const bool bBad = !bGiantFrame && (bOwnView ? (bBehind || bLensInBody || HeadDist < 45.f) : (HeadDist < 150.f || bBehind || bCovered));
	// lg.CamSteady (CS::Engage): a view bad for under 0.35 s is left as it is (a pillar, a rope, a lamp passing behind
	// him); an urgent one is taken at once, as before: the lens in his capsule or a mesh or within 75 cm of his head, a boss
	// in the fight, the player's own look-up
	// (as the arm comes in out of a fight the head's 75 cm waits EngageAfterS like every other bad view; md2 48.27 s: 72 cm for one frame as
	// he set off from the centre lamp, and the view went 12.5 degrees down for a second)
	const bool bUrgent = !bSteady || bOwnView || Boss != nullptr || bLensInBody || bBuried || CS::HeadUrgent(HeadDist, bCalm);
	if (bBad && !bUrgent && HeadDist < CS::UrgentHeadCm && BadFor + Dt < CS::EngageAfterS) bPassFrame = true;
	if (bUrgent && bBad) ProbeWhy |= CS::WhyUrgent;
	BadFor = CS::BadTime(BadFor, bBad, Dt);
	const bool bEngage = bSteady ? CS::Engage(BadFor, bBad, bUrgent) : bBad;
	bool bGuardLens = false;
	FVector GLens = POV.Location;
	FRotator GRot = POV.Rotation;

	if (bEngage || bActive)
	{
		bActive = true;
		SearchCool -= Dt;
		if (bEngage && SearchCool <= 0.f)
		{
			// the open side: swing round him and raise; a near head, a covered Arin and a big turn all cost
			SearchCool = 0.1f;
			float Best = -1e9f, CurScore = -1e9f;
			float BestYaw = 0.f, BestUp = 0.f;
			// (LGCore/LGCamSteady.h 9: in steady play with no boss a 10 degree raise first, each degree of raise costing
			// more than a degree of turn, and a crowded place costing as much as a hidden head)
			float Ups[4];
			CS::SearchUps(bLevelPlay, Ups);
			for (const float Up : Ups)
				for (float Yaw : { 0.f, 25.f, -25.f, 50.f, -50.f, 80.f, -80.f, 115.f, -115.f })
				{
					if (Up > 50.f && !(bR6 && (Boss || bR7))) continue;
					// (the player's own look-up: round him if it must, never down)
					if (bOwnView && Up > 0.f) continue;
					FVector Lens;
					const float Hd = Try(Yaw, Up, Lens);
					float S = FMath::Min(Hd, 230.f) - 0.45f * FMath::Abs(Yaw) - (bLevelPlay ? CS::SearchLevelRaiseCost : CS::SearchRaiseCost) * Up - 0.2f * FMath::Abs(Yaw - Swing) - 0.2f * FMath::Abs(Up - Raise);
					// (a place that would not win with all of him seen and nothing against it is not looked at further)
					const bool bCurrent = FMath::IsNearlyEqual(Yaw, WantSwing) && FMath::IsNearlyEqual(Up, WantRaise);
					if (!bCurrent && S + (bR6 && (Boss || bR7) ? 260.f : 0.f) <= Best) continue;
					if (bLevelPlay && LensClutter(W, Lens, 35.f, { Arin }) >= 2) S -= CS::SearchClutterCost;
					if (bR6 && (Boss || bR7))
					{
						// (seen share first: a raised view over the boss's arms beats a level one behind them)
						const FRotator R(Band(static_cast<float>(FRotator::NormalizeAxis(Ctrl.Pitch)) - Up), Ctrl.Yaw + Yaw, 0.f);
						S += 260.f * SeenFrac(Lens, R) + (WorldBetween(W, Head, Lens, 0.f, { Arin }) ? -200.f : 0.f);
						if (bR7 && (WorldBetween(W, Lens, Head, 0.f, { Arin }) || LensInside(W, Lens, { Arin }))) S -= 200.f;
					}
					else if (BossCovers(Lens)) S -= 160.f;
					if (bCurrent) CurScore = S;
					if (S > Best) { Best = S; BestYaw = Yaw; BestUp = Up; }
				}
			// (the current pick keeps its place unless another is clearly better: no flicking between two sides)
			if (Best > CurScore + 12.f) { WantSwing = BestYaw; WantRaise = BestUp; }
		}
		// home again once the plain view has been fine for 0.4 s
		Clear = bBad ? 0.f : Clear + Dt;
		if (Clear > 0.4f) { WantSwing = 0.f; WantRaise = 0.f; }
		// (the player's own look-up is never raised over him: a raise left from before it lets go at once)
		if (bOwnView) WantRaise = 0.f;
		// (CS::RaiseHold: once the view it answers is fine again, its raise and turn grow no further)
		if (bSteady)
		{
			WantSwing = CS::RaiseHold(Swing, WantSwing, bBad, Clear > 0.4f);
			WantRaise = CS::RaiseHold(Raise, WantRaise, bBad, Clear > 0.4f);
		}
		// (lg.CamSteady: eased over 0.25 s in and 0.45 s home; an urgent view as before, 0.12)
		const float EaseS = bSteady ? CS::GuardEase(bUrgent && bBad, Clear > 0.4f) : 0.12f;
		Swing += (WantSwing - Swing) * Damp(EaseS, Dt);
		Raise += (WantRaise - Raise) * Damp(EaseS, Dt);
		if (!bBad && Clear > 0.4f && FMath::Abs(Swing) < 0.5f && FMath::Abs(Raise) < 0.5f)
		{
			bActive = false;
			Swing = Raise = 0.f;
		}
		else
		{
			FVector Lens;
			Try(Swing, Raise, Lens);
			if (bSteady) Lens = GuardOut(Lens);
			// (the rig's drift and kicks ride on top of the turn. 1.0.49, the EYE tour: both halves of the difference taken
			// the short way round: a controller keeps a view 60 degrees down as pitch 300, so the raw difference was -360 and
			// half of it threw a downward EYE view 180 degrees over, to the band's top and the lens under the ground)
			const FRotator Delta = POV.Rotation - Ctrl;
			GLens = Lens;
			GRot = FRotator(Band(static_cast<float>(FRotator::NormalizeAxis(Ctrl.Pitch)) - Raise) + FRotator::NormalizeAxis(Delta.Pitch) * 0.5f, Ctrl.Yaw + Swing + FRotator::NormalizeAxis(Delta.Yaw) * 0.5f, POV.Rotation.Roll);
			bGuardLens = true;
		}
	}
	// lg.CamSteady (CS::Mix): the guard's view is blended with the arm's, in over 0.12 s and out over 0.22 s (an urgent
	// one at once): its lens stands on his unlagged pivot with a narrower shoulder, so its first and last frames jumped
	if (bSteady)
	{
		GuardMix = CS::Mix(GuardMix, bGuardLens, bUrgent && bBad, CS::GuardInS, CS::GuardOutS, Dt);
		if (GuardMix > 0.f)
		{
			if (!bGuardLens)
			{
				// (easing out after it let go: its own plain view at the player's turn)
				Try(0.f, 0.f, GLens);
				GLens = GuardOut(GLens);
				const FRotator Delta = POV.Rotation - Ctrl;
				GRot = FRotator(Band(static_cast<float>(FRotator::NormalizeAxis(Ctrl.Pitch))) + FRotator::NormalizeAxis(Delta.Pitch) * 0.5f, Ctrl.Yaw + FRotator::NormalizeAxis(Delta.Yaw) * 0.5f, POV.Rotation.Roll);
			}
			POV.Location = FMath::Lerp(POV.Location, GLens, GuardMix);
			POV.Rotation = FMath::Lerp(POV.Rotation, GRot, GuardMix);
		}
		else GuardReach = -1.f;
	}
	else
	{
		GuardMix = 0.f;
		if (bGuardLens)
		{
			POV.Location = GLens;
			POV.Rotation = GRot;
		}
	}
	// Arin kept inside the frame (r5: cut off at the bottom-left edge for 8 s of the Rimegorge's Drowned fight,
	// the lock-on's shoulder offset and a far foe pushing him off): when his chest goes past 62% of the half-frame to the
	// left or right, or 50% down, the view turns toward him until it is back at 50% / 40%
	if (bR6 && !bOwnView)
	{
		FVector2D Sc;
		const float Asp = Aspect();
		const float T = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 5.f, 170.f)) * 0.5f), Tv = T / FMath::Max(0.1f, Asp);
		float WantYaw = 0.f, WantPitch = 0.f;
		// (the view arrives fresh each frame from the arm: the nudge is measured on it and added on top)
		const FRotator Base = POV.Rotation;
		// (LGCore/LGCamSteady.h 12: in steady play measured on a steady point on his axis at chest height, and once it
		// looks down held until that point is back at 40%)
		FVector NudgeAt = Chest;
		if (bSteady)
		{
			const FVector Ax = Arin->GetActorLocation();
			NudgeAimZ = NudgeAimZ < 0.f ? static_cast<float>(Chest.Z - Ax.Z) : NudgeAimZ + (static_cast<float>(Chest.Z - Ax.Z) - NudgeAimZ) * Damp(CS::NudgeAimS, Dt);
			NudgeAt = FVector(Ax.X, Ax.Y, Ax.Z + RigStepZ + NudgeAimZ);
		}
		if (LGUE3::Project(NudgeAt, POV.Location, Base, POV.FOV, Asp, Sc))
		{
			if (Sc.X < -0.62f) WantYaw = FMath::RadiansToDegrees(FMath::Atan((Sc.X + 0.5f) * T));
			else if (Sc.X > 0.62f) WantYaw = FMath::RadiansToDegrees(FMath::Atan((Sc.X - 0.5f) * T));
			if (bSteady) WantPitch = CS::NudgeWantPitch(static_cast<float>(Sc.Y), Tv, bNudgeDown);
			else if (Sc.Y < -0.5f) WantPitch = FMath::RadiansToDegrees(FMath::Atan((Sc.Y + 0.4f) * Tv));
		}
		// (LGCore/LGCamSteady.h 19): round the arm's pull-in the look down waits for his chest to have been low PassAfterS (md2
		// 36.13 s: the arm in at the R2 lamp pillar for 0.53 s as he set off, 3.5 degrees down for 0.9 s); one already down is kept
		NudgeLowFor = CS::BadTime(NudgeLowFor, WantPitch < 0.f, Dt);
		if (const float Kept = CS::NudgePassPitch(WantPitch, NudgeLowFor, bCalm, bNudgeDown); Kept != WantPitch)
		{
			WantPitch = Kept;
			bPassFrame = true;
		}
		bNudgeDown = bSteady && WantPitch < 0.f;
		NudgeYaw += (WantYaw - NudgeYaw) * Damp(0.25f, Dt);
		NudgePitch += (WantPitch - NudgePitch) * Damp(0.25f, Dt);
		POV.Rotation = FRotator(Base.Pitch + NudgePitch, Base.Yaw + NudgeYaw, Base.Roll);
		bR6FixFrame = bR6FixFrame || FMath::Abs(NudgeYaw) > 0.5f || FMath::Abs(NudgePitch) > 0.5f;
	}
	else
	{
		NudgeYaw = NudgePitch = NudgeLowFor = 0.f;
		bNudgeDown = false;
	}
	// never a lens down among the stems or below his hips in play (the scouts2 fight: 6 of 21 frames in its first
	// 10 s were briar mesh or near-black, the lens 1.2 m off and 20 cm above the snow, the HUD over them): the arm's own
	// swept end instead, looking down on him, when that end is clear (not in a boss fight: the giants are framed from
	// below on purpose, GiantFraming)
	if (LGUE3::R9On() && !Boss && !bGiantFrame && !bOwnView)
	{
		const float FeetZ = Arin->GetActorLocation().Z - CapH;
		const FVector Lc = POV.Location;
		const bool bLow = Lc.Z < FeetZ + 0.62f * Height;
		const int32 Clutter = LensClutter(W, Lc, 35.f, { Arin });
		const bool bIn = LensInside(W, Lc, { Arin }) != nullptr;
		static const bool bDbg = FParse::Param(LGLaunch::Line(), TEXT("devCamDebug"));
		if (bDbg && (bLow || Clutter || bIn || bActive))
			UE_LOG(LogLastGod, Log, TEXT("CamDebug t=%.2f lens %s rel %s ctrl %s root rel %s swing %.0f raise %.0f active %d bad(head %.0f behind %d covered %d) low %d clutter %d in %d"), W->GetTimeSeconds(), *Lc.ToCompactString(), *(Lc - Arin->GetActorLocation()).ToCompactString(),
				*Ctrl.ToCompactString(), *(Root - Arin->GetActorLocation()).ToCompactString(), Swing, Raise, bActive ? 1 : 0, HeadDist, bBehind ? 1 : 0, bCovered ? 1 : 0, bLow ? 1 : 0, Clutter, bIn ? 1 : 0);
		if (bSteady)
		{
			// lg.CamSteady (CS::R9Pitch, CS::R9Step): the same tries, at the control pitch taken the short way round (a
			// controller keeps -6 as 354, so the first try was always 15 down, whatever the view), eased in over 0.06 s, held
			// 0.3 s after its reason passes and eased out over 0.18 s (it moved the lens for single frames among the porch's
			// pillars), aimed at a steady point on his axis at chest height, not the chest bone that sways with each step
			const FVector At = Arin->GetActorLocation();
			const float StepZ = Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f;
			R9AimZ = R9AimZ < 0.f ? Chest.Z - At.Z : R9AimZ + ((Chest.Z - At.Z) - R9AimZ) * Damp(CS::R9AimS, Dt);
			const FVector Aim(At.X, At.Y, At.Z + StepZ + R9AimZ);
			auto R9Lens = [&](float Down, FVector& Out)
			{
				const FRotator R(CS::R9Pitch(static_cast<float>(Ctrl.Pitch), Down), Ctrl.Yaw + Swing, 0.f);
				const FVector End = Root - R.Vector() * ArmLen + FRotationMatrix(R).TransformVector(Sock * FVector(1.f, 0.8f, 1.f));
				float T = 1.f;
				FHitResult Hit;
				if (LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 18.f, QC) && !Hit.bStartPenetrating) T = Hit.Time;
				if (WorldBetween(W, Root, End, 10.f, { Arin }, &Hit) && !Hit.bStartPenetrating) T = FMath::Min(T, Hit.Time);
				Out = Root + (End - Root) * FMath::Max(0.3f, T - 0.03f);
				return !(Out.Z < FeetZ + 0.62f * Height || LensClutter(W, Out, 35.f, { Arin }) >= 2 || LensInside(W, Out, { Arin }));
			};
			bool bFound = false;
			float FoundDown = R9.Down;
			FVector Lens = POV.Location;
			// (CS::R9Tries, CS::R9MayLook: the try in use first, kept while it works; while the guard holds any of the
			// view, only for a lens inside a mesh)
			// (LGCore/LGCamSteady.h 19: round the arm's pull-in only for a reason that has held PassAfterS, or while its answer is
			// still held; md2 73.50 s: two meshes round the lens for 2 frames at the gate, the rule on for 1.67 s, 10.9 degrees down)
			R9For = CS::BadTime(R9For, bLow || Clutter >= 2 || bIn, Dt);
			const bool bR9Waited = CS::R9Waited(R9, R9For, bCalm);
			if (!bR9Waited && R9For > 0.f) bPassFrame = true;
			if (bR9Waited && CS::R9MayLook(bLow || Clutter >= 2 || bIn, bIn, GuardMix))
			{
				float Tries[4];
				const int32 N = CS::R9Tries(R9, Tries);
				for (int32 K = 0; K < N && !bFound; ++K)
					if (R9Lens(Tries[K], Lens)) { bFound = true; FoundDown = Tries[K]; }
			}
			if (CS::R9Step(R9, bFound, FoundDown, Dt))
			{
				// (the lens at the eased Down, its reach along that line in at once and out over ArmOutS)
				R9Lens(R9.DownNow, Lens);
				const FVector RL = Lens - Root;
				const float RNow = static_cast<float>(RL.Size());
				R9.Reach = CS::Reach(R9.Reach, RNow, Dt);
				if (RNow > 1.f && R9.Reach < RNow - 0.5f) Lens = Root + RL / RNow * R9.Reach;
				if (bDbg && bFound) UE_LOG(LogLastGod, Log, TEXT("CamDebug r9: lens moved from %s to %s (down %.0f, mix %.2f)"), *(Lc - At).ToCompactString(), *(Lens - At).ToCompactString(), FoundDown, R9.Mix);
				const FRotator Look = (Aim - Lens).Rotation();
				POV.Location = FMath::Lerp(POV.Location, Lens, R9.Mix);
				POV.Rotation = FMath::Lerp(POV.Rotation, FRotator(Look.Pitch, Look.Yaw, 0.f), R9.Mix);
				bR6FixFrame = true;
				if (bFound) ++R9LensFixes;
			}
		}
		else if (bLow || Clutter >= 2 || bIn)
		{
			// (the plain arm at the player's own yaw, pitched at least 15 degrees down, swept on the camera channel and through
			// what a player sees; and a raised one if that is no better)
			for (const float Down : { 15.f, 30.f, 45.f })
			{
				const FRotator R(FMath::Min(Ctrl.Pitch, -Down), Ctrl.Yaw + Swing, 0.f);
				const FVector End = Root - R.Vector() * ArmLen + FRotationMatrix(R).TransformVector(Sock * FVector(1.f, 0.8f, 1.f));
				float T = 1.f;
				FHitResult Hit;
				if (LGUE3::SweepLens(W, Hit, Root, End, ECC_Camera, 18.f, QC) && !Hit.bStartPenetrating) T = Hit.Time;
				if (WorldBetween(W, Root, End, 10.f, { Arin }, &Hit) && !Hit.bStartPenetrating) T = FMath::Min(T, Hit.Time);
				const FVector Lens = Root + (End - Root) * FMath::Max(0.3f, T - 0.03f);
				if (Lens.Z < FeetZ + 0.62f * Height || LensClutter(W, Lens, 35.f, { Arin }) >= 2 || LensInside(W, Lens, { Arin })) continue;
				if (bDbg) UE_LOG(LogLastGod, Log, TEXT("CamDebug r9: lens moved from %s to %s (down %.0f, t %.2f)"), *(Lc - Arin->GetActorLocation()).ToCompactString(), *(Lens - Arin->GetActorLocation()).ToCompactString(), Down, T);
				POV.Location = Lens;
				// (looking at his chest from there)
				const FRotator Look = (Chest - Lens).Rotation();
				POV.Rotation = FRotator(Look.Pitch, Look.Yaw, 0.f);
				bR6FixFrame = true;
				++R9LensFixes;
				break;
			}
		}
	}
	else
	{
		R9 = CS::FR9();
		R9For = 0.f;
	}
	// the player's own look-up or EYE view: a lens inside a mesh or down among stems comes in along its arm toward
	// the pivot (the view's turn as the player left it) to the first place that is clear
	if (bOwnView && !bGiantFrame)
	{
		const FVector Lc = POV.Location;
		// (the EYE tour: and a lens just inside a wall's face, which only one of LensInside's six rays reaches: on
		// the wall site, three frames of the view easing back from EYE stood 6 cm into the wall behind him)
		if (LensInside(W, Lc, { Arin }) || LensInWall(W, Lc, Arin) || LensClutter(W, Lc, 35.f, { Arin }) >= 2)
		{
			bool bFixed = false;
			for (const float K : { 0.85f, 0.7f, 0.55f, 0.45f, 0.35f })
			{
				const FVector Lens = Root + (Lc - Root) * K;
				if (LensInside(W, Lens, { Arin }) || LensInWall(W, Lens, Arin) || LensClutter(W, Lens, 35.f, { Arin }) >= 2) continue;
				POV.Location = Lens;
				++EyeLensFixes;
				bFixed = true;
				break;
			}
			// (none of those clear, by a wall with props along it: the lens stands in front of the first thing the arm's line
			// meets, a 12 cm ball swept from the pivot on the camera and the sight channels)
			if (!bFixed)
			{
				FCollisionQueryParams QS(SCENE_QUERY_STAT(LGEyeLensSweep), true, Arin);
				float T = 1.f;
				for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility })
				{
					FHitResult Hit;
					if (W->SweepSingleByChannel(Hit, Root, Lc, FQuat::Identity, Ch, FCollisionShape::MakeSphere(12.f), QS) && !Hit.bStartPenetrating) T = FMath::Min(T, Hit.Time);
				}
				if (T < 1.f)
				{
					POV.Location = Root + (Lc - Root) * FMath::Max(0.f, T - 0.03f);
					++EyeLensFixes;
				}
			}
		}
	}
	// the last guard: his head and the hair on it hide while the lens is within 1.2 m of it (or inside his capsule)
	const FVector Lf = POV.Location;
	const FVector Feet = Arin->GetActorLocation() - FVector(0.f, 0.f, CapH);
	const bool bInCapsule = FVector::Dist2D(Lf, Arin->GetActorLocation()) < CapR + 8.f && Lf.Z > Feet.Z - 5.f && Lf.Z < Feet.Z + CapH * 2.f + 25.f;
	const float Hd = FVector::Dist(Lf, Head);
#if !UE_BUILD_SHIPPING
	// (two hidden-head frames in the Raincaller Captain's fight, none said where: what the lens's
	// line from his head meets when it comes this close, once per stretch)
	if ((Hd < 120.f || bInCapsule) && !bHeadHidden && !Arin->IsCinematic())
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGHeadHideWhy), true, Arin);
		const bool bHit = W->SweepSingleByChannel(Hit, Head, Head + (Lf - Head).GetSafeNormal() * 400.f, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Q);
		UE_LOG(LogLastGod, Log, TEXT("CamGuard: head hidden in play: lens %.0f cm from his head (capsule %d), Arin %s, lens %s, the arm's line meets %s at %.0f cm"), Hd, bInCapsule ? 1 : 0,
			*Arin->GetActorLocation().ToCompactString(), *Lf.ToCompactString(), bHit ? *GetNameSafe(Hit.GetActor()) : TEXT("nothing"), bHit ? Hit.Distance : -1.f);
	}
#endif
	if (Hd < 120.f || bInCapsule) SetHeadHidden(Arin, true);
	else if (Hd > 135.f) SetHeadHidden(Arin, false);
}

// lg.CamSteady (CS::Reach): the engine's arm comes in at once when something stands between Arin and its lens, and
// went back out at once when it had passed; here its lens goes back out along the arm's own line over 0.08 s instead (the
// part of the line the engine's probe just found clear)
void ULGCameraGuard::SteadyArm(const USpringArmComponent* Arm, const FVector& Root, const FVector& Sock, float Dt, FMinimalViewInfo& POV)
{
	namespace CS = LGCore::CamSteady;
	const FVector Want = Arm->GetUnfixedCameraPosition();
	const FVector Line = Want - Root;
	const float Full = static_cast<float>(Line.Size());
	if (Full < 1.f)
	{
		ArmReach = -1.f;
		return;
	}
	const FVector Dir = Line / Full;
	// (how far out the engine's lens stands along that line this frame)
	// (Sock, the arm's end once it has passed the see-through props)
	const float Now = FMath::Clamp(static_cast<float>(FVector::DotProduct(Sock - Root, Dir)), 0.f, Full);
	// (the first frame, or the pivot moved further than a frame's run: a respawn or a scene's cut takes the arm as it is)
	if (FVector::Dist(Root, ArmRoot) > 150.f) ArmReach = -1.f;
	ArmRoot = Root;
	ArmReach = CS::Reach(ArmReach, Now, Dt);
	if (ArmReach < Now - 0.5f) POV.Location -= Dir * (Now - ArmReach);
}

// (LGCore/LGCamSteady.h 10): the guard's play state as at the first play frame
void ULGCameraGuard::ClearPlay()
{
	Swing = Raise = WantSwing = WantRaise = SearchCool = Clear = 0.f;
	bActive = false;
	BadFor = GuardMix = 0.f;
	R9 = LGCore::CamSteady::FR9();
	R9AimZ = ArmReach = GuardReach = NudgeAimZ = -1.f;
	Level = LGCore::CamSteady::FLevel();
	NudgeYaw = NudgePitch = 0.f;
	bNudgeDown = bPlayPivot = false;
	ProbeWhy = 0;
	// (the passing-thing clocks)
	R9For = NudgeLowFor = 0.f;
	ArmPullAgo = LGCore::CamSteady::PassNever;
	bPassFrame = false;
	// (the way round a solid thing)
	SolidWay = LGCore::CamSteady::FSolid();
	SolidReach = 1.f;
	SolidFoeFor = 0.f;
	SolidMay = LGCore::CamSteady::EMay::Any;
	SolidPlainYaw = 1000.f;
	bSolidFrame = false;
	// (the governor starts again from the rules' view, on the next frame: on a respawn's frame the plain view taken
	// before this still stands where he died, up to 11 m off, and an offset from it would be held and eased home at 4 cm a
	// frame)
	Gov = LGCore::CamSteady::FGov();
	bGovMay = bGovBase = false;
}

// (LGCore/LGCamSteady.h 14): each static mesh of the level classed by its own box (its mesh's bounds times its
// scale, the half nearest the world's up as its height), its mesh's name and whether only its collision is there (its actor
// hidden in the game); the see-through ones tagged LGSeeThrough and kept for the hide at the lens. Their collision is left
// as the level made it: bodies still stop at a lamp; only the camera's own queries pass them
void ULGCameraGuard::TagSeeThrough(UWorld* W)
{
	namespace CS = LGCore::CamSteady;
	SeeProps.Reset();
	SoftProps.Reset();
	SolidProps.Reset();
	SoftIn.Reset();
	int32 Kinds[6] = {};
	int32 Boxes = 0;
	static const bool bLog = !UE_BUILD_SHIPPING && FParse::Param(LGLaunch::Line(), TEXT("devPropsLog"));
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->GetStaticMesh()) continue;
		if (C->ComponentHasTag(ULGLivingFire::StoryTag())) continue; // (the altar's fire is never taken away from in front of him)
		const AActor* O = C->GetOwner();
		const bool bBody = !O || O->IsA<APawn>() || O->IsA<ASkeletalMeshActor>() || Cast<USkeletalMeshComponent>(C->GetAttachParent()) != nullptr;
		const FVector Ext = C->GetStaticMesh()->GetBounds().BoxExtent * C->GetComponentScale().GetAbs();
		const FQuat Q = C->GetComponentQuat();
		const double UpX = FMath::Abs(Q.GetAxisX().Z), UpY = FMath::Abs(Q.GetAxisY().Z), UpZ = FMath::Abs(Q.GetAxisZ().Z);
		const int32 Up = UpZ >= UpX && UpZ >= UpY ? 2 : (UpY >= UpX ? 1 : 0);
		const float E[3] = { static_cast<float>(Ext.X), static_cast<float>(Ext.Y), static_cast<float>(Ext.Z) };
		const bool bHiddenOwner = O && O->IsHidden();
		const CS::ESee K = CS::SeeKind(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName()), E[(Up + 1) % 3], E[(Up + 2) % 3], E[Up], C->Bounds.SphereRadius, bHiddenOwner, C->IsA<UInstancedStaticMeshComponent>(), bBody);
		if (!CS::SeeThrough(K)) continue;
		C->ComponentTags.AddUnique(SeeTag());
		SeeProps.Add(C);
		// (foliage or cloth, by its mesh's name or a two-sided material)
		bool bTwoSided = false, bCutOut = false;
		for (int32 M = 0; M < C->GetNumMaterials(); ++M)
			if (const UMaterialInterface* Mt = C->GetMaterial(M); Mt && Mt->IsTwoSided()) { bTwoSided = true; bCutOut = bCutOut || Mt->GetBlendMode() != BLEND_Opaque; }
		// (a two-sided material alone is no foliage: the packs' posts and crates have one too)
		const std::string MeshName = TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName());
		const bool bSoft = LGUE3::SolidOn() ? CS::SolidSoft(MeshName, bTwoSided, bCutOut) : CS::SeeSoft(MeshName, bTwoSided);
		if (bSoft) SoftProps.Add(C);
		// (LGCore/LGCamSteady.h 20: what the arm passes and a player sees: the lens goes round it; not a rope, a thin
		// rod, a flame or a collision-only box)
		const bool bThing = CS::SolidThing(MeshName, E[(Up + 1) % 3], E[(Up + 2) % 3], E[Up], bHiddenOwner);
		if (bThing) SolidProps.Add(C);
		++Kinds[static_cast<int32>(K)];
		Boxes += bHiddenOwner ? 1 : 0;
		if (bLog) UE_LOG(LogLastGod, Log, TEXT("CameraGuard see-through %s %s (%s) half %.0f x %.0f x %.0f r %.0f at %s%s%s"), ANSI_TO_TCHAR(CS::SeeName(K)), *C->GetStaticMesh()->GetName(), O ? *O->GetName() : TEXT("-"),
			E[(Up + 1) % 3], E[(Up + 2) % 3], E[Up], C->Bounds.SphereRadius, *C->Bounds.Origin.ToCompactString(), bSoft ? TEXT(" soft") : bTwoSided ? TEXT(" two-sided") : TEXT(""), bThing ? TEXT(" obstacle") : TEXT(""));
	}
	SeeThroughProps = SeeProps.Num();
	UE_LOG(LogLastGod, Log, TEXT("CameraGuard camera3: %d see-through props (%d posts, %d small, %d rods, %d sheets, %d by name), %d of them collision-only boxes, %d soft (foliage or cloth); camera7 %s: %d obstacles the lens goes round"),
		SeeThroughProps, Kinds[static_cast<int32>(CS::ESee::Post)], Kinds[static_cast<int32>(CS::ESee::Small)], Kinds[static_cast<int32>(CS::ESee::Rod)], Kinds[static_cast<int32>(CS::ESee::Sheet)], Kinds[static_cast<int32>(CS::ESee::Named)], Boxes, SoftProps.Num(), LGUE3::SolidOn() ? TEXT("on") : TEXT("off"), SolidProps.Num());
}

// (LGCore/LGCamSteady.h 14): a drawn see-through prop that has stood between the final lens and both his head and his
// chest for SeeCoverLookS (thumb or EYE) is hidden, and shown again once he has not been behind it for SeeShowS; one
// hidden by the level or another rule is left to it. (HideProps above looks from the arm's lens before it is taken out
// past such a prop, and leaves what stops bodies) (the lens inside a soft prop's core, in its mesh's own space
// (LGCore::CamSteady::SoftLensIn)
static bool SoftLensIn(const UPrimitiveComponent* C, const FVector& Lens, float Margin)
{
	const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
	if (!S || !S->GetStaticMesh()) return false;
	const FBox Bx = S->GetStaticMesh()->GetBoundingBox();
	const FTransform& X = C->GetComponentTransform();
	const FVector Sc = X.GetScale3D().GetAbs();
	// (the margin in centimetres, in the mesh's own units)
	const FVector Lc = X.InverseTransformPosition(Lens) * Sc;
	return LGCore::CamSteady::SoftLensIn(V3Of(Lc), V3Of(Bx.Min * Sc), V3Of(Bx.Max * Sc), Margin);
}

void ULGCameraGuard::HideSeeThrough(const ALGCharacter* Arin, const FVector& Lens, float Dt)
{
	namespace CS = LGCore::CamSteady;
	const bool bOn = LGUE3::SeeOn();
	FVector Head, Chest;
	float Height = 180.f;
	const bool bBody = bOn && LGUE3::BodyPoints(Arin, Head, Chest, Height);
	// (its own surface where a ray can meet it, else its mesh's box)
	auto Over = [&Lens](UPrimitiveComponent* C, const FVector& P)
	{
		if (C->IsQueryCollisionEnabled())
		{
			FHitResult H;
			const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSeeCover), true);
			return C->LineTraceComponent(H, Lens, P, Q);
		}
		const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
		if (!S || !S->GetStaticMesh()) return false;
		const FBox Bx = S->GetStaticMesh()->GetBoundingBox();
		const FTransform& X = C->GetComponentTransform();
		return CS::SegInBox(V3Of(X.InverseTransformPosition(Lens)), V3Of(X.InverseTransformPosition(P)), V3Of(Bx.Min), V3Of(Bx.Max));
	};
	if (bOn)
		for (const TWeakObjectPtr<UPrimitiveComponent>& P : SeeProps)
		{
			UPrimitiveComponent* C = P.Get();
			if (!C || !C->IsRegistered() || SeeHidden.Contains(C)) continue;
			const FBoxSphereBounds& B = C->Bounds;
			const AActor* O = C->GetOwner();
			// (the lens inside two-sided foliage or cloth, which the arm passes into: hidden after SoftLensInS)
			if (SoftProps.Contains(C) && !C->bHiddenInGame && !(O && O->IsHidden()) && FVector::DistSquared(B.Origin, Lens) <= FMath::Square(B.SphereRadius))
			{
				if (SoftLensIn(C, Lens, 0.f))
				{
					if ((SoftIn.FindOrAdd(C, 0.f) += Dt) >= CS::SoftLensInS)
					{
#if !UE_BUILD_SHIPPING
						UE_LOG(LogLastGod, Log, TEXT("CamGuard hide see %s/%s lens inside (soft)%s"), *GetNameSafe(O), *GetNameSafe(C), Arin && Arin->IsFreeLooking() ? TEXT(" (eye)") : TEXT(""));
#endif
						C->SetHiddenInGame(true);
						SeeHidden.Add(C, 0.f);
						SoftIn.Remove(C);
						SeeCover.Remove(C);
						++SeeHides; ++SoftHides;
						continue;
					}
				}
				else if (SoftIn.Num()) SoftIn.Remove(C);
			}
			else if (SoftIn.Num()) SoftIn.Remove(C);
			// (a thing that covers him is an obstacle: SolidLens goes round it, it is never hidden)
			if (LGUE3::SolidOn()) continue;
			const bool bLine = bBody && FMath::PointDistToSegmentSquared(B.Origin, Lens, Chest) <= FMath::Square(B.SphereRadius + 60.f);
			if (!bLine) { if (SeeCover.Num()) SeeCover.Remove(C); continue; }
			if (C->bHiddenInGame || (O && O->IsHidden())) continue;
			// (a prop is hidden only while it truly stands between the lens and both his chest and his head, for
			// SeeCoverLookS, the thumb's turn as EYE's; never for the lens being near its box: a lens inside a mesh sees none of it)
			bool bHide = false;
			if (Over(C, Chest) && Over(C, Head)) bHide = (SeeCover.FindOrAdd(C, 0.f) += Dt) >= CS::SeeCoverLookS;
			else if (SeeCover.Num()) SeeCover.Remove(C);
			if (!bHide) continue;
#if !UE_BUILD_SHIPPING
			UE_LOG(LogLastGod, Log, TEXT("CamGuard hide see %s/%s cover%s"), *GetNameSafe(O), *GetNameSafe(C), Arin && Arin->IsFreeLooking() ? TEXT(" (eye)") : TEXT(""));
#endif
			C->SetHiddenInGame(true);
			SeeHidden.Add(C, 0.f);
			SeeCover.Remove(C);
			++SeeHides;
		}
	for (auto It = SeeHidden.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* C = It.Key().Get();
		if (!C) { It.RemoveCurrent(); continue; }
		// (a soft thing is away only while the lens is in it, not for as long as it covers him after)
		const bool bIn = bOn && ((!LGUE3::SolidOn() && bBody && (Over(C, Chest) || Over(C, Head))) || (SoftProps.Contains(C) && SoftLensIn(C, Lens, 10.f)));
		It.Value() = bIn ? 0.f : It.Value() + Dt;
		if (It.Value() > CS::SeeShowS)
		{
			if (!PropHidden.Contains(C) && !NearHidden.Contains(C)) C->SetHiddenInGame(false);
			It.RemoveCurrent();
		}
	}
}

void ULGCameraGuard::RestoreSee()
{
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, float>& P : SeeHidden)
		if (UPrimitiveComponent* C = P.Key.Get(); C && !PropHidden.Contains(C) && !NearHidden.Contains(C)) C->SetHiddenInGame(false);
	SeeHidden.Reset();
	SeeCover.Reset();
}

// (LGCore/LGCamSteady.h 20): does a prop stand between A and B: its own surface where a ray can meet it (Room > 0: a
// ball of that radius swept), else its mesh's box
static bool SolidOver(const UPrimitiveComponent* C, const FVector& A, const FVector& B, float Room)
{
	namespace CS = LGCore::CamSteady;
	UPrimitiveComponent* M = const_cast<UPrimitiveComponent*>(C);
	if (C->IsQueryCollisionEnabled())
	{
		FHitResult H;
		if (Room > 0.f) return M->SweepComponent(H, A, B, FQuat::Identity, FCollisionShape::MakeSphere(Room), true);
		const FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidOver), true);
		return M->LineTraceComponent(H, A, B, Q);
	}
	const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
	if (!S || !S->GetStaticMesh()) return false;
	const FBox Bx = S->GetStaticMesh()->GetBoundingBox();
	const FTransform& X = C->GetComponentTransform();
	const FVector Sc = X.GetScale3D().GetAbs(), Grow(Room);
	return CS::SegInBox(V3Of(X.InverseTransformPosition(A) * Sc), V3Of(X.InverseTransformPosition(B) * Sc), V3Of(Bx.Min * Sc - Grow), V3Of(Bx.Max * Sc + Grow));
}
// the lens in a prop or within Cm of it (its own box: a post, a crate, a barrel fill theirs; an odd shape where its collision
// says so)
static bool SolidAt(const UPrimitiveComponent* C, const FVector& L, float Cm)
{
	namespace CS = LGCore::CamSteady;
	const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
	if (!S || !S->GetStaticMesh()) return false;
	const FBox Bx = S->GetStaticMesh()->GetBoundingBox();
	const FTransform& X = C->GetComponentTransform();
	const FVector Sc = X.GetScale3D().GetAbs();
	if (!CS::SeeLensIn(V3Of(X.InverseTransformPosition(L) * Sc), V3Of(Bx.Min * Sc), V3Of(Bx.Max * Sc), Cm)) return false;
	return !C->IsQueryCollisionEnabled() || C->OverlapComponent(L, FQuat::Identity, FCollisionShape::MakeSphere(FMath::Max(1.f, Cm)));
}

// what stands between a lens and Arin, and round the lens, as a player sees it: the drawn obstacles the arm passes (SolidProps,
// those within Range of him), and everything real (WorldBetween)
void ULGCameraGuard::SolidNear(const FVector& At, float Range, TArray<const UPrimitiveComponent*, TInlineAllocator<24>>& Out) const
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& P : SolidProps)
	{
		const UPrimitiveComponent* C = P.Get();
		if (!C || !C->IsRegistered() || C->bHiddenInGame || !C->IsVisible()) continue;
		if (FVector::DistSquared(C->Bounds.Origin, At) > FMath::Square(C->Bounds.SphereRadius + Range)) continue;
		if (const AActor* O = C->GetOwner(); O && O->IsHidden()) continue;
		Out.Add(C);
	}
}

// is he covered from a lens (LGCore::CamSteady::SolidCovered: his head, his chest and a side of it), or, with Room, does
// anything come within Room cm of the lines to his head and his chest (the last SolidShortCm at his own end left out: what he
// leans on). Soft props (leaves, cloth) by their own surface, no room asked of them
bool ULGCameraGuard::SolidCovers(const ALGCharacter* Arin, const TArray<const UPrimitiveComponent*, TInlineAllocator<24>>& Near, const FVector& L, const FVector& Head, const FVector& Chest, float Room) const
{
	namespace CS = LGCore::CamSteady;
	const UWorld* W = Arin->GetWorld();
	auto Hid = [&](const FVector& P)
	{
		for (const UPrimitiveComponent* C : Near)
		{
			if (FMath::PointDistToSegmentSquared(C->Bounds.Origin, L, P) > FMath::Square(C->Bounds.SphereRadius + Room)) continue;
			if (SolidOver(C, L, P, 0.f)) return true;
			if (Room > 0.f && !SoftProps.Contains(const_cast<UPrimitiveComponent*>(C)) && SolidOver(C, L, P + (L - P).GetClampedToMaxSize(CS::SolidShortCm), Room)) return true;
		}
		// (walls, rock, trunks, the props that answer only the props channel; the see-through ones are done above)
		const FSeeSkip Real(true);
		return WorldBetween(W, L, P, 0.f, { Arin }) || (Room > 0.f && WorldBetween(W, L, P + (L - P).GetClampedToMaxSize(CS::SolidShortCm), Room, { Arin }));
	};
	if (Room > 0.f) return Hid(Head) || Hid(Chest);
	if (!Hid(Chest) || !Hid(Head)) return false;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Chest - L).GetSafeNormal() * CS::SolidSideCm;
	return CS::SolidCovered(true, true, Hid(Chest - Side), Hid(Chest + Side));
}

// (LGCore/LGCamSteady.h 20b) the living man-sized foes drawn within Range of the pivot, where they stand and the way they go in the
// view that turns about it by RateDegS: a boss's view has rules of its own
void ULGCameraGuard::FoeBodies(const ALGCharacter* Arin, const FVector& Pivot, float Range, float RateDegS, FFoeBodies& Out)
{
	const FVector His = Arin->GetVelocity();
	for (TActorIterator<ALGEnemy> It(Arin->GetWorld()); It; ++It)
	{
		const ALGEnemy* E = *It;
		if (!E || E->IsDead() || E->IsHidden() || E->IsBoss() || LGUE3::PutAway(E)) continue;
		const FVector P = E->GetActorLocation();
		if (FVector::Dist2D(P, Pivot) > Range) continue;
		const double Feet = E->GetFeetZ();
		const FVector V = E->GetVelocity() - His;
		Out.Add(LGCore::CamSteady::FoeOf(P.X, P.Y, Feet, Feet + E->GetBodyHeight() * 100.0, V.X, V.Y, RateDegS, P.X - Pivot.X, P.Y - Pivot.Y));
	}
}

// the boss a view owes to a player: the living one of this fight, near Arin and in the picture (a burned stone stood
// between the lens and Veyr for 3.5 s of his third phase: the lens went round what covers Arin alone)
const ALGEnemy* ULGCameraGuard::SolidBoss(const ALGCharacter* Arin, const FMinimalViewInfo& POV, FVector& Head, FVector& Chest) const
{
	const ALGEnemy* B = PlayBoss(Arin);
	float Height = 0.f;
	if (!B || B->InSignature() || LGUE3::PutAway(B) || !LGUE3::BodyPoints(B, Head, Chest, Height)) return nullptr;
	const FVector To = Chest - POV.Location;
	const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<float>(POV.Rotation.Yaw), static_cast<float>(To.Rotation().Yaw)));
	return LGCore::CamSteady::SolidOwesBoss(static_cast<float>(FVector::Dist2D(Chest, Arin->GetActorLocation())), Off, POV.FOV * 0.5f) ? B : nullptr;
}

// the view's last stage in play. What the rules before it made of the view
// is the plain view here; where something drawn has covered Arin for SolidCoverS, or the lens rests in a solid thing, the lens
// goes round it to the nearest clear place, eased, and comes home once the plain view has had room for SolidHomeS. It moves the
// view only by its own turn, raise and pull in (CS::SolidPlace), so he keeps his place on the screen. It stands down (eased
// home) under a spoken line's framing, in the drake's yard (that fight's own lens) and as he falls to his death; a scene, a
// respawn or a blend clears it (ClearPlay)
void ULGCameraGuard::SolidLens(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV)
{
	namespace CS = LGCore::CamSteady;
#if !UE_BUILD_SHIPPING
	// (QA: what the stage costs, a line every 900 frames: the mean, the dearest frame and the places it tried, the frames over
	// half a millisecond, the mean of a frame that looked and tried none)
	static double CostSum = 0.0, CostMax = 0.0, LookSum = 0.0;
	static int32 CostN = 0, CostMaxTries = 0, CostOver = 0, LookN = 0;
	int32 CostTries = 0;
	bool bCostLook = false;
	const uint64 Cost0 = FPlatformTime::Cycles64();
	ON_SCOPE_EXIT
	{
		const double Us = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Cost0) * 1000.0;
		CostSum += Us;
		if (Us > CostMax) { CostMax = Us; CostMaxTries = CostTries; }
		CostOver += Us > 500.0 ? 1 : 0;
		if (bCostLook && CostTries == 0) { LookSum += Us; ++LookN; }
		if (++CostN >= 900)
		{
			UE_LOG(LogLastGod, Log, TEXT("CamGuard round a solid: %.1f us a frame, %.0f us at most (%d places tried), %d over 500 us, a look %.0f us, %d obstacles"), CostSum / CostN, CostMax, CostMaxTries, CostOver, LookN ? LookSum / LookN : 0.0, SolidProps.Num());
			CostSum = CostMax = LookSum = 0.0;
			CostN = CostMaxTries = CostOver = LookN = 0;
		}
	};
#endif
	bSolidFrame = false;
	UWorld* W = Arin->GetWorld();
	const USpringArmComponent* Arm = Arin->GetSpringArm();
	FVector Head, Chest;
	float Height = 180.f;
	// (bGovBase: a play view this frame, and not a respawn's: ClearPlay takes it away)
	if (!LGUE3::SolidOn() || !Arm || !bGovBase || !LGUE3::BodyPoints(Arin, Head, Chest, Height))
	{
		SolidWay = CS::FSolid();
		SolidReach = 1.f;
		SolidFoeFor = 0.f;
		SolidPlainYaw = 1000.f;
		return;
	}
	const FVector Pivot = Arm->GetComponentLocation() + Arm->TargetOffset, L0 = POV.Location;
	const float R0 = static_cast<float>(FVector::Dist(L0, Pivot)), P0 = FRotator::NormalizeAxis(POV.Rotation.Pitch), Y0 = FRotator::NormalizeAxis(POV.Rotation.Yaw);
	if (R0 < 1.f) return;
	// (how fast the plain view turns: his thumb, the follow, another rule's framing)
	const float RateDegS = SolidPlainYaw > 360.f ? 0.f : FMath::FindDeltaAngleDegrees(SolidPlainYaw, Y0) / FMath::Max(Dt, 1e-4f);
	const float TurnDegS = SolidPlainYaw > 360.f ? 0.f : FMath::Sqrt(FMath::Square(RateDegS * FMath::Cos(FMath::DegreesToRadians(P0))) + FMath::Square((P0 - SolidPlainPitch) / FMath::Max(Dt, 1e-4f)));
	SolidPlainYaw = Y0;
	SolidPlainPitch = P0;
	if (!SolidWay.bOn && SolidWay.CoverFor <= 0.f && SolidWay.InFor <= 0.f && CS::SolidHome(SolidWay.Now) && SolidReach >= 1.f && ++SolidSkip % CS::SolidCalmFrames) return;
#if !UE_BUILD_SHIPPING
	bCostLook = true;
#endif
	const bool bOwnView = ULGCameraRig::LookUpOn() && (Arin->IsFreeLooking() || (Arin->GetCameraRig() && Arin->GetCameraRig()->GetLookUpShare() > 0.02f));
	float DrakeMin = 0.f, DrakeMax = 0.f, DrakeLens = 0.f;
	const bool bAside = TalkBlend > 0.f || SincePlay < 0.25f || Arin->IsFallDying() || LGDrakeYard::Lens(W, Arin->GetActorLocation(), DrakeMin, DrakeMax, DrakeLens);
	TArray<const UPrimitiveComponent*, TInlineAllocator<24>> Near;
	if (!bAside) SolidNear(Chest, FMath::Max(R0, 100.f) + 60.f, Near);
	auto Against = [&](const FVector& L, float Cm)
	{
		for (const UPrimitiveComponent* C : Near)
			if (!SoftProps.Contains(const_cast<UPrimitiveComponent*>(C)) && FVector::DistSquared(C->Bounds.Origin, L) < FMath::Square(C->Bounds.SphereRadius + Cm) && SolidAt(C, L, Cm)) return true;
		return false;
	};
	// (20b: foes, by their bodies alone, no traces; none in a finisher or another shot that frames him its own way)
	FFoeBodies Bodies;
	const ALGEnemy* Fin = Arin->GetFinisherFoe();
	const bool bOwnShot = (Fin && Fin->InFinisher()) || Arin->IsFinisherScene() || (Arin->GetCameraRig() && Arin->GetCameraRig()->HasOwnShot());
	if (!bAside && !bOwnShot && LGUE3::FoesOn()) FoeBodies(Arin, Pivot, R0 + 150.f, RateDegS, Bodies);
	const bool bArinOver = !bAside && !bOwnView && SolidCovers(Arin, Near, L0, Head, Chest, 0.f);
	// (and the boss he fights, lg.CamBossSolid; not while his own hand turns the view)
	FVector BossHead = FVector::ZeroVector, BossChest = FVector::ZeroVector;
	const bool bAskBoss = CVarCamBossSolid.GetValueOnGameThread() != 0 && !bAside && !bOwnShot && !bOwnView && SolidBoss(Arin, POV, BossHead, BossChest);
	TArray<const UPrimitiveComponent*, TInlineAllocator<24>> BossNear;
	if (bAskBoss) SolidNear(BossChest, static_cast<float>(FVector::Dist(L0, BossChest)) + 60.f, BossNear);
	auto BossOver = [&](const FVector& L, float Room) { return bAskBoss && SolidCovers(Arin, BossNear, L, BossHead, BossChest, Room); };
	const bool bBossHid = BossOver(L0, 0.f);
	const bool bThing = bArinOver || bBossHid, bInThing = !bAside && Against(L0, CS::SolidAgainstCm);
	const float TanH = FMath::Tan(FMath::DegreesToRadians(POV.FOV) * 0.5f);
	const CS::FFoeView View0{ V3Of(L0), P0, Y0, TanH, TanH / FMath::Max(0.1f, Aspect()) };
	auto ViewAt = [&](const CS::FSolidAt& At) { CS::FFoeView V = View0; V.L = CS::SolidPlace(View0.L, V3Of(Pivot), V.Pitch, V.Yaw, At); return V; };
	const CS::TFoes<FFoeBodies> Men(Bodies, V3Of(Pivot), V3Of(Head), V3Of(Chest));
	const bool bFoeOver = !bOwnView && Men.Over(View0, SolidWay.bOn), bFoeAt = Men.Fills(View0, SolidWay.bOn), bFoePasses = !bFoeOver && !bOwnView && Men.Over(View0, true);
	const bool bCovered = bThing || bFoeOver, bAgainst = bInThing || bFoeAt;
	// (what it may do goes with what is in the way: a solid thing as ever, a foe the little that clears him, less
	// with the lock-on)
	const CS::EMay FoeMay = Arin->GetLockTarget() ? CS::EMay::Lock : CS::EMay::Small;
	if (bThing || bInThing) SolidMay = CS::EMay::Any;
	else if (bFoeOver || bFoeAt || SolidMay != CS::EMay::Any)
	{
		SolidMay = FoeMay;
		SolidWay.Side = Men.Side(ViewAt(SolidWay.Now));
	}
	// (the way home asks for room, only while it stands off the plain view)
	const bool bRoom = !bCovered && !bAgainst && (bAside || bOwnView || !SolidWay.bOn || (!Men.Lines(Men.Now, View0.L, CS::SolidRoomCm) && !SolidCovers(Arin, Near, L0, Head, Chest, CS::SolidSeeCm) && !BossOver(L0, CS::SolidKeepCm)));
	if (bAside) { SolidWay.bOn = false; SolidWay.CoverFor = SolidWay.InFor = 0.f; }
	// how far in the arm may come: no nearer his head or the clamps' focus than SolidMinCm (EYE and the look-up: SolidOwnMinCm)
	const FVector In = (L0 - Pivot) / R0, PF = Pivot - (Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f)), PH = Pivot - Head;
	const float MinCm = bOwnView ? CS::SolidOwnMinCm : CS::SolidMinCm;
	const float MinReach = FMath::Max(CS::ReachAtDistance(PF.X, PF.Y, PF.Z, In.X, In.Y, In.Z, MinCm), CS::ReachAtDistance(PH.X, PH.Y, PH.Z, In.X, In.Y, In.Z, MinCm));
	const float MaxIn = FMath::Clamp(1.f - MinReach / R0, 0.f, 0.6f);
	const bool bBoss = PlayBoss(Arin) != nullptr;
	// the foes a place must keep out of (a boss; with lg.CamFoes 0 any foe: the rig puts a small one away 160 cm from the lens)
	TArray<FVector4, TInlineAllocator<12>> Foes;
	const CS::V3 LensNow = ViewAt(SolidWay.Now).L;
	auto PlaceOk = [&](const CS::FSolidAt& At, float Room)
	{
#if !UE_BUILD_SHIPPING
		++CostTries;
#endif
		float P = P0, Y = Y0;
		const FVector L = FOf(CS::SolidPlace(V3Of(L0), V3Of(Pivot), P, Y, At));
		// (20b: clear of every foe when it gets there; the place it holds waits out one who crosses it)
		if (Room < CS::SolidRoomCm ? SolidFoeFor >= CS::SolidCoverS : bOwnView ? CS::FoesFill(Men.Soon, ViewAt(At)) >= CS::FoeFillRoom : !Men.Clear(LensNow, ViewAt(At), Room, SolidMay == CS::EMay::Any || SolidWay.bLess)) return false;
		// (a raise the pitch band would undo is none)
		if (At.Up > 0.f && !FMath::IsNearlyEqual(bBoss ? LGCore::ClampBossViewPitch(P) : ULGCameraRig::ClampPlayPitch(P, false), P, 0.5f)) return false;
		// (the test most places fail comes first, the dear ones last)
		if (Against(L, Room) || (!bOwnView && SolidCovers(Arin, Near, L, Head, Chest, Room < CS::SolidRoomCm ? Room : CS::SolidSeeCm))) return false;
		// (Arin first: covered himself, any place that shows him will do)
		if (!bArinOver && BossOver(L, Room < CS::SolidRoomCm ? 0.f : CS::SolidKeepCm)) return false;
		const FSeeSkip Real(true);
		// (nothing real between his pivot and it, a wall no nearer than the governor lets pass: not the far side of a wall)
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidLens), false, Arin);
		FHitResult Hit;
		if ((LGUE3::SweepLens(W, Hit, Pivot, L, ECC_Camera, Room < CS::SolidRoomCm ? CS::SolidWallKeepCm : CS::SolidWallCm, Q) && !Hit.bStartPenetrating) || WorldBetween(W, Pivot, L, 0.f, { Arin }) || LensInWall(W, L, Arin) || LensInside(W, L, { Arin }) || LensClutter(W, L, 35.f, { Arin }) >= 2) return false;
		if (Room >= CS::SolidRoomCm)
			for (const FVector4& F : Foes)
				if (FVector2D::Distance(FVector2D(L), FVector2D(F.X, F.Y)) < F.W && L.Z < F.Z) return false;
		return true;
	};
	if (SolidWay.bOn || bCovered || bAgainst)
		for (TActorIterator<ALGEnemy> It(W); It; ++It)
			if (!It->IsDead() && !It->IsHidden() && (It->IsBoss() || !LGUE3::FoesOn()) && FVector::Dist2D(It->GetActorLocation(), Pivot) < R0 + 600.f)
				Foes.Add(FVector4(It->GetActorLocation().X, It->GetActorLocation().Y, It->GetFeetZ() + It->GetBodyHeight() * 100.f + 60.f, It->GetBodyRadius() * 100.f + 75.f));
	const FSeeSkip SeeScope(true);
	const CS::FSolidAt WantWas = SolidWay.Want;
	const bool bOnWas = SolidWay.bOn;
	CS::SolidStep(SolidWay, bCovered, bAgainst, bRoom, R0, MaxIn, bOwnView, Dt, PlaceOk, Bodies.Num() > 0, TurnDegS, !Arin->IsFreeLooking() && CS::RecenterNow(Arin->GetVelocity().Size2D()), SolidMay, bFoePasses);
#if !UE_BUILD_SHIPPING
	if (SolidWay.bOn && !bOnWas) UE_LOG(LogLastGod, Log, TEXT("CamGuard round a solid: %s%s, lens %.0f cm from his pivot"), bArinOver ? TEXT("he is covered") : bBossHid ? TEXT("the boss is covered") : bFoeOver ? TEXT("a foe covers him") : bInThing ? TEXT("the lens stands in it") : TEXT("a foe fills the picture"), Arin->GetLockTarget() ? TEXT(" (locked on)") : TEXT(""), R0);
	if (SolidWay.bOn && !CS::SolidSame(WantWas, SolidWay.Want)) UE_LOG(LogLastGod, Log, TEXT("CamGuard round a solid: to %.0f deg, up %.0f, in %.2f"), SolidWay.Want.Yaw, SolidWay.Want.Up, SolidWay.Want.In);
#endif
	if (CS::SolidHome(SolidWay.Now) && SolidReach >= 1.f) { SolidFoeFor = 0.f; return; }
	float P = P0, Y = Y0;
	FVector L = FOf(CS::SolidPlace(V3Of(L0), V3Of(Pivot), P, Y, SolidWay.Now));
	// (a wall's edge between two clear places: before it on its own line, eased; what the plain view's own line meets is no news)
	const FVector Off = L - Pivot;
	const float Full = static_cast<float>(Off.Size());
	if (Full > 1.f)
	{
		auto Free = [&](const FVector& To, float Len)
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGSolidWay), false, Arin);
			FHitResult Hit;
			return LGUE3::SweepLens(W, Hit, Pivot, To, ECC_Camera, 10.f, Q) && !Hit.bStartPenetrating ? static_cast<float>(Hit.Distance) / Len : 1.f;
		};
		const float Share = Free(L, Full);
		SolidReach = CS::SolidShare(SolidReach, Share, Share < 1.f ? Free(L0, R0) : 1.f, Full, Dt);
		L = Pivot + Off * SolidReach;
	}
	// (20b: a foe in the way of the place it goes to or stands at)
	SolidFoeFor = SolidWay.bOn && !CS::SolidHome(SolidWay.Want) ? Men.Spent(SolidFoeFor, ViewAt(SolidWay.Want), Dt) : 0.f;
	POV.Location = L;
	POV.Rotation.Pitch = P;
	POV.Rotation.Yaw = Y;
	bSolidFrame = bR6FixFrame = true;
	++SolidFrames;
}

#if !UE_BUILD_SHIPPING
// QA (the camera probe's sc=, si= and sh=): from the final lens, is he covered by something drawn (1; 2: by a foe alone), does
// the lens stand in or against a solid thing, how many solid things does the guard have hidden (the soft ones the lens is
// inside of not counted)
bool ULGCameraGuard::BossHidden(const ALGCharacter* Arin, const FMinimalViewInfo& POV) const
{
	FVector Head, Chest;
	if (!Arin || !SolidBoss(Arin, POV, Head, Chest)) return false;
	TArray<const UPrimitiveComponent*, TInlineAllocator<24>> Near;
	SolidNear(Chest, static_cast<float>(FVector::Dist(POV.Location, Chest)) + 60.f, Near);
	return SolidCovers(Arin, Near, POV.Location, Head, Chest, 0.f);
}

void ULGCameraGuard::SolidCensus(const ALGCharacter* Arin, const FVector& Lens, int32& Covered, bool& bIn, int32& Hidden) const
{
	bIn = false;
	Covered = Hidden = 0;
	FVector Head, Chest;
	float Height = 180.f;
	if (!Arin || !LGUE3::BodyPoints(Arin, Head, Chest, Height)) return;
	TArray<const UPrimitiveComponent*, TInlineAllocator<24>> Near;
	SolidNear(Chest, static_cast<float>(FVector::Dist(Lens, Chest)) + 60.f, Near);
	FFoeBodies Bodies;
	FoeBodies(Arin, Chest, static_cast<float>(FVector::Dist(Lens, Chest)) + 100.f, 0.f, Bodies);
	Covered = SolidCovers(Arin, Near, Lens, Head, Chest, 0.f) ? 1 : LGCore::CamSteady::FoesOver(Bodies, V3Of(Lens), V3Of(Head), V3Of(Chest)) ? 2 : 0;
	for (const UPrimitiveComponent* C : Near)
		if (!SoftProps.Contains(const_cast<UPrimitiveComponent*>(C)) && SolidAt(C, Lens, 2.f)) { bIn = true; break; }
	TSet<const UPrimitiveComponent*> Hid;
	for (const auto* Map : { &PropHidden, &NearHidden, &SeeHidden })
		for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, float>& P : *Map)
			if (const UPrimitiveComponent* C = P.Key.Get(); C && C->bHiddenInGame && !(Map == &SeeHidden && SoftProps.Contains(P.Key))) Hid.Add(C);
	Hidden = Hid.Num();
}
#endif

// (LGCore/LGCamSteady.h 15): the camera manager's last word on a play view. The plain view is the arm's own lens
// with its collision taken off and its turn, the pitch held to the play band (the arm turned about its lagged pivot); the
// rules' view is what the guard, the low-lens rule, the level answer, the nudge, the arm's collision and let-go, the band
// clamp and the wall rules made of it. The offset between them, in the plain view's own frame, is governed (CS::Govern).
// Where the governed lens would stand in scenery or in him, behind something from his pivot that the rules' lens is not
// behind, or within 12 cm of a wall while the rules' lens is clear of all of it, that is a true lens-in-wall emergency and
// the rules' lens is taken whole. The aim then keeps him in the frame (CS::GovKeepFrame)
bool ULGCameraGuard::Govern(const ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bSkip)
{
	namespace CS = LGCore::CamSteady;
	bGovFrame = bGovEmergency = false;
	FollowCm = 0.f;
	UWorld* W = Arin ? Arin->GetWorld() : nullptr;
	if (!W) return false;
	const FSeeSkip SeeScope(true);
	const float T = FMath::Clamp(Dt, 0.f, 0.1f);
	const USpringArmComponent* Arm = Arin->GetSpringArm();
	const UCharacterMovementComponent* Move = Arin->GetCharacterMovement();
	bool bMoved = false;
	// (not: a boss near, EYE or the look-up, a fall, a scene, the giant framing, a scene's hand-off, the views the guard did
	// not make this frame; loose in the air and under a spoken line's framing, so an offset held as he jumps eases out)
	if (!LGUE3::GovernOn() || bSkip || !bGovBase || !bGovMay || !Arm || !Move || Arin->IsCinematic() || (LGUE3::R8On() && SincePlay < 0.25f))
		Gov.bOn = false;
	else
	{
		const float Loose = !Move->IsMovingOnGround() || TalkBlend > 0.f ? CS::GovLooseMul : 1.f;
		const FRotator Raw(FRotator::NormalizeAxis(GovBaseRot.Pitch), GovBaseRot.Yaw, 0.f);
		const FRotator Base(ULGCameraRig::ClampPlayPitch(Raw.Pitch, false), Raw.Yaw, 0.f);
		const FVector Origin = Arm->PreviousDesiredLoc;
		const FVector ArmLens = Origin + FRotationMatrix(Base).TransformVector(FRotationMatrix(Raw).InverseTransformVector(GovBaseLens - Origin));
		// (LGCore/LGCamSteady.h 16; b26: 180 of Chapter II's 227 zoom jumps and 268 of Chapter III's 327 were the arm's own
		// lag, 27 cm of a blow's step leaving the lens 14.7 cm behind in one frame): the plain view follows him along the arm.
		// Its lens stands on the line from his pivot this frame through the arm's lens, at the arm's own length, so the lag's
		// part of the lens's distance is in the governed offset and moves 4 cm a frame at most; across the arm the lag is kept
		const FVector Pivot = Arm->GetComponentLocation() + Arm->TargetOffset;
		const bool bFollow = LGUE3::FollowOn();
		const FVector BaseLens = bFollow ? FOf(CS::FollowLens(V3Of(ArmLens), V3Of(Origin), V3Of(Pivot))) : ArmLens;
		if (bFollow) FollowCm = CS::FollowLagCm(V3Of(ArmLens), V3Of(Origin), V3Of(Pivot));
		const CS::V3 WantOff = CS::ToView(V3Of(POV.Location - BaseLens), Base.Pitch, Base.Yaw);
		const float WantP = FRotator::NormalizeAxis(POV.Rotation.Pitch - Base.Pitch), WantY = FRotator::NormalizeAxis(POV.Rotation.Yaw - Base.Yaw);
		CS::FGov Next = Gov;
		CS::Govern(Next, WantOff, WantP, WantY, T, false, Loose);
		// (his steady point: the clamps' focus, eased through a step)
		const FVector Focus = Arin->GetActorLocation() + FVector(0.f, 0.f, 60.f + (Arin->GetCameraRig() ? Arin->GetCameraRig()->GetStepOffsetZ() : 0.f));
		const double RulesDist = FVector::Dist(POV.Location, Focus);
		FVector GL = BaseLens + FOf(CS::FromView(Next.Lens, Base.Pitch, Base.Yaw));
		if (FVector::Dist(GL, Focus) < FMath::Min<double>(CS::GovFloorCm, RulesDist))
		{
			GL = FOf(CS::GovFloor(V3Of(GL), V3Of(Focus), RulesDist));
			Next.Lens = CS::ToView(V3Of(GL - BaseLens), Base.Pitch, Base.Yaw);
		}
		FRotator GR(ULGCameraRig::ClampPlayPitch(FRotator::NormalizeAxis(Base.Pitch + Next.Pitch), false), Base.Yaw + Next.Yaw, POV.Rotation.Roll);
		const bool bLensOff = !GL.Equals(POV.Location, 0.5f);
		bool bEmergency = false, bWhole = false;
		if (bLensOff)
		{
			const FVector Root = Pivot;
			FVector Head, Chest;
			float Height = 180.f;
			const bool bBody = LGUE3::BodyPoints(Arin, Head, Chest, Height);
			const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
			const FVector At = Arin->GetActorLocation();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGCamGovern), false, Arin);
			const ECollisionChannel Probe = Arm->ProbeChannel.GetValue();
			// in him or in scenery; behind something from his pivot (and what); within 12 cm of a wall on the way there
			auto In = [&](const FVector& L)
			{
				if (Cap && FVector::Dist2D(L, At) < Cap->GetScaledCapsuleRadius() + 10.f && FMath::Abs(L.Z - At.Z) < Cap->GetScaledCapsuleHalfHeight() + 20.f) return true;
				if (bBody && FVector::Dist(L, Head) < 35.f) return true;
				return LensInWall(W, L, Arin);
			};
			auto Behind = [&](const FVector& L) -> const UPrimitiveComponent*
			{
				FHitResult Hit;
				return WorldBetween(W, Root, L, 0.f, { Arin }, &Hit) ? Hit.GetComponent() : nullptr;
			};
			auto Graze = [&](const FVector& L)
			{
				FHitResult Hit;
				return LGUE3::SweepLens(W, Hit, Root, L, Probe, 12.f, Q) || LGUE3::SweepLens(W, Hit, Root, L, ECC_Camera, 12.f, Q);
			};
			// (verify: a governed lens in a wall always gives way. The wall rule leaves the rules' own lens 6 cm off a wall,
			// which the 12 cm ball also meets: asked to be clear of it, that lens never counted, and the governed one stayed in or
			// behind the wall)
			if (In(GL)) bEmergency = true;
			else if (const UPrimitiveComponent* B = Behind(GL)) bEmergency = Behind(POV.Location) != B;
			else bEmergency = Graze(GL) && !Graze(POV.Location) && !In(POV.Location) && !Behind(POV.Location);
			// (LGCore/LGCamSteady.h 20: off the plain view round a solid thing, a wall near the lens, not in it: only as much
			// of the way to the rules' lens as clears that wall)
			if (bEmergency && bSolidFrame && !In(GL) && !Behind(GL))
			{
				const FVector From = GL;
				const float Way = CS::GovLeast([&](float S) { const FVector L = FMath::Lerp(From, POV.Location, S); return !Graze(L) && !In(L) && !Behind(L); });
				if (Way < 1.f)
				{
					GL = FMath::Lerp(From, POV.Location, Way);
					CS::GovLensNow(Next, CS::ToView(V3Of(GL - BaseLens), Base.Pitch, Base.Yaw));
					bEmergency = false;
					++GovEmergencies;
					bGovEmergency = true;
				}
			}
		}
		if (bEmergency)
		{
			// (the lens only: the rules' lens whole; the aim stays governed, but for a lens right at him)
			CS::GovLensNow(Next, WantOff);
			GL = POV.Location;
			bWhole = RulesDist < CS::GovCloseCm;
			++GovEmergencies;
			bGovEmergency = true;
		}
		// Arin kept in the frame where the rules' view has him there; where the band stops that aim short of him, the rules' view
		// whole
		if (!bWhole)
		{
			const float TanH = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 5.f, 170.f)) * 0.5f), TanV = TanH / FMath::Max(0.1f, Aspect());
			FVector2D Rules, Now;
			if (LGUE3::Project(Focus, POV.Location, POV.Rotation, POV.FOV, Aspect(), Rules) && LGCore::Stage::AirHeadInFrame(true, Rules.X, Rules.Y))
			{
				float KP = FRotator::NormalizeAxis(GR.Pitch), KY = GR.Yaw;
				if (CS::GovKeepFrame(V3Of(Focus - GL), KP, KY, TanH, TanV, Rules.X, Rules.Y, T, Loose))
				{
					GR = FRotator(ULGCameraRig::ClampPlayPitch(KP, false), KY, POV.Rotation.Roll);
					Next.Pitch = FRotator::NormalizeAxis(GR.Pitch - Base.Pitch);
					Next.Yaw = FRotator::NormalizeAxis(GR.Yaw - Base.Yaw);
					++GovKeeps;
					const bool bSeen = LGUE3::Project(Focus, GL, GR, POV.FOV, Aspect(), Now);
					bWhole = !LGCore::Stage::AirHeadInFrame(bSeen, Now.X, Now.Y);
				}
			}
		}
		if (bWhole)
		{
			CS::Govern(Next, WantOff, WantP, WantY, T, true);
			GL = POV.Location;
			GR = POV.Rotation;
		}
		Gov = Next;
		const bool bDiffers = !GL.Equals(POV.Location, 0.5f) || FMath::Abs(FRotator::NormalizeAxis(GR.Pitch - POV.Rotation.Pitch)) > 0.01f || FMath::Abs(FRotator::NormalizeAxis(GR.Yaw - POV.Rotation.Yaw)) > 0.01f;
		if (bDiffers)
		{
			POV.Location = GL;
			POV.Rotation = GR;
			bGovFrame = bMoved = true;
			++GovFrames;
		}
	}
	HideSeeThrough(Arin, POV.Location, T);
	return bMoved;
}

void ULGCameraGuard::SetHeadHidden(ALGCharacter* Arin, bool bHide)
{
	if (!Arin || bHide == bHeadHidden) return;
	USkeletalMeshComponent* Body = Arin->GetMesh();
	if (!Body) return;
	const FName Bone = Body->GetBoneIndex(TEXT("head")) != INDEX_NONE ? FName(TEXT("head")) : Body->GetBoneIndex(TEXT("neck_02")) != INDEX_NONE ? FName(TEXT("neck_02")) : NAME_None;
	if (Bone.IsNone()) return;
	bHeadHidden = bHide;
	// (a head of its own that copies the body's bones, LG::AttachMetaFace, is not hidden with this one: the bone was only left where it
	// stood while the body went on, and that head hung torn off his neck for as long as the lens was near. It stays on him)
	if (!Body->IsBoneHidden(Body->GetBoneIndex(Bone)))
		for (const UActorComponent* C : Arin->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace")))
			if (const USkeletalMeshComponent* Own = Cast<USkeletalMeshComponent>(C); Own && Cast<ULGHeadAnimInstance>(Own->GetAnimInstance())) return;
	if (bHide) Body->HideBoneByName(Bone, PBO_None);
	else Body->UnHideBoneByName(Bone);
}

// ---------------------------------------------------------------- cutscenes
bool ULGCameraGuard::Stays(const UPrimitiveComponent* C, int32 Inst) const
{
	if (!C || CVarNothingVanishes.GetValueOnGameThread() == 0) return false;
	if (C->ComponentHasTag(TEXT("LGStays"))) return true;
	// (the village's well, the level's own stones: the raid, the hood, the shrine's stone and the last evening are all told by it)
	const UWorld* W = C->GetWorld();
	if (const ALGGameMode* M = W && C->GetOwner() && C->GetOwner()->IsA<AStaticMeshActor>() && W->GetMapName().Contains(TEXT("L_Chapter1_Village")) ? W->GetAuthGameMode<ALGGameMode>() : nullptr)
		if (C->Bounds.SphereRadius < 400.f && FVector::Dist2D(C->Bounds.Origin, M->GetWellWorld()) < 200.f) return true;
	return !bCineCutNow && CineKept.Contains(TPair<TWeakObjectPtr<UPrimitiveComponent>, int32>(const_cast<UPrimitiveComponent*>(C), Inst));
}

// a thing out of the lens's way for the rest of the scene; SceneSeen brings it back in the same frame when it was seen
void ULGCameraGuard::PutAway(UPrimitiveComponent* C, int32 Inst, const FBox& Box)
{
	CineNow.Add({ C, Inst, Box });
	++CineHides;
#if !UE_BUILD_SHIPPING
	const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C);
	const UNiagaraComponent* N = Cast<UNiagaraComponent>(C);
	UE_LOG(LogLastGod, Log, TEXT("CamGuard hide scene %s/%s%s (%s) at %s shot %d at %.2f s"), *GetNameSafe(C ? C->GetOwner() : nullptr), *GetNameSafe(C), Inst >= 0 ? *FString::Printf(TEXT("[%d]"), Inst) : TEXT(""),
		M ? *GetNameSafe(M->GetStaticMesh()) : N ? *GetNameSafe(N->GetAsset()) : TEXT("-"), *Box.GetCenter().ToCompactString(), ShotIndex, ShotAge);
#endif
}

void ULGCameraGuard::SceneSeen(const ALGChapterDirector* D, const FMinimalViewInfo& Keyed, const FMinimalViewInfo& Final, float Dt)
{
	namespace SL = LGCore::SceneLens;
	const bool bCut = !bPictured || FVector::Dist(Final.Location, PicturedAt) > 60.f + 900.f * Dt || FMath::Abs(FRotator::NormalizeAxis(Final.Rotation.Yaw - PicturedRot.Yaw)) > 20.f || FMath::Abs(FRotator::NormalizeAxis(Final.Rotation.Pitch - PicturedRot.Pitch)) > 20.f;
	PictureAge = bCut ? 0.f : PictureAge + Dt;
	if (bCut) CineKept.Reset();
	const float HTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(PicturedFov, 5.f, 170.f)) * 0.5f), VTan = HTan / FMath::Max(0.1f, Aspect());
	int32 Back = 0;
	for (const FCineAway& A : CineNow)
	{
		UPrimitiveComponent* C = A.C.Get();
		if (!C) continue;
		bool bSeen = false;
		if (bPictured && A.Box.IsValid)
		{
			SL::FAhead P[8];
			for (int32 K = 0; K < 8; ++K)
			{
				const FVector V = PicturedRot.UnrotateVector(FVector(K & 1 ? A.Box.Max.X : A.Box.Min.X, K & 2 ? A.Box.Max.Y : A.Box.Min.Y, K & 4 ? A.Box.Max.Z : A.Box.Min.Z) - PicturedAt);
				P[K] = { V.X, V.Y, V.Z };
			}
			bSeen = SL::BoxInPicture(P, HTan, VTan);
		}
		const bool bFresh = PictureAge <= SL::FreshCutS;
		if (SL::MayPutAway(bFresh, bSeen)) continue;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogLastGod, Log, TEXT("CamGuard hide scene %s/%s: %.2f s into the picture, in view%s"), *GetNameSafe(C->GetOwner()), *GetNameSafe(C), PictureAge, CVarNothingVanishes.GetValueOnGameThread() != 0 ? TEXT(": it stays") : TEXT(""));
#endif
		if (CVarNothingVanishes.GetValueOnGameThread() == 0) continue;
		if (A.Inst < 0)
		{
			C->SetHiddenInGame(false);
			CineHidden.Remove(C);
		}
		else if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C))
			if (TMap<int32, FTransform>* Saved = CineInstXf.Find(I))
				if (const FTransform* X = Saved->Find(A.Inst))
				{
					I->UpdateInstanceTransform(A.Inst, *X, true, true, true);
					Saved->Remove(A.Inst);
				}
		CineKept.Add(TPair<TWeakObjectPtr<UPrimitiveComponent>, int32>(C, A.Inst));
		++Back;
		++CineRefused;
	}
	const int32 Gone = CineNow.Num() - Back;
	CineNow.Reset();
#if !UE_BUILD_SHIPPING
	if (!CineRows().IsEmpty())
	{
		// (the bodies move their bones though nothing is drawn, so that the faces are where a player has them)
		static float Next = 0.f, Bodies = 0.f;
		static FString Scene;
		static int32 Went = 0, Kept = 0;
		static FString Text;
		if (Scene != D->GetCutName() || D->GetSceneTime() + 0.5f < Next) { Scene = D->GetCutName(); Next = D->GetSceneTime(); Bodies = 0.f; Went = Kept = 0; }
		Went += Gone; Kept += Back;
		if ((Bodies -= Dt) <= 0.f)
		{
			Bodies = 0.5f;
			for (TObjectIterator<USkeletalMeshComponent> It; It; ++It) if (It->GetWorld() == D->GetWorld()) It->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		if (D->GetSceneTime() >= Next || bCut)
		{
			while (Next <= D->GetSceneTime()) Next += 0.1f;
			const FLGLine* Ln = D->FramingLine();
			const UPointLightComponent* Lamp = Key && !Key->IsHidden() ? Cast<UPointLightComponent>(Key->GetLightComponent()) : nullptr;
			FVector LH = FVector::ZeroVector, LC;
			float LHt = 180.f;
			const bool bOn = Lamp && KeyOn.IsValid() && LGUE3::BodyPoints(KeyOn.Get(), LH, LC, LHt);
			const float Lux = bOn ? Lamp->Intensity / FMath::Max(0.25f, static_cast<float>(FVector::DistSquared(LH, Key->GetActorLocation())) / 10000.f) : 0.f;
			auto View = [](const FMinimalViewInfo& V) { return FString::Printf(TEXT("[%.0f,%.0f,%.0f,%.1f,%.1f,%.1f]"), V.Location.X, V.Location.Y, V.Location.Z, FRotator::NormalizeAxis(V.Rotation.Pitch), FRotator::NormalizeAxis(V.Rotation.Yaw), V.FOV); };
			Text += FString::Printf(TEXT("{\"scene\":\"%s\",\"t\":%.2f,\"cut\":%d,\"keyed\":%s,\"shown\":%s,\"line\":%.2f,\"who\":\"%s\",\"lamp\":%.2f,\"on\":\"%s\",\"lift\":%.0f,\"went\":%d,\"kept\":%d,\"dof\":%.0f,\"held\":%d}\n"), *Scene, D->GetSceneTime(), bCut ? 1 : 0, *View(Keyed), *View(Final),
				Ln ? Ln->At : -1.f, Ln ? *Ln->Speaker : TEXT(""), Lux, *GetNameSafe(bOn ? KeyOn.Get() : nullptr), R9Lift, Went, Kept, Final.PostProcessSettings.bOverride_DepthOfFieldFocalDistance ? Final.PostProcessSettings.DepthOfFieldFocalDistance : 0.f, R36HoldLeft > 0.f && !R36ShotText.IsEmpty() ? 1 : 0);
			Went = Kept = 0;
			if (Text.Len() > 4000 || bCut) { FFileHelper::SaveStringToFile(Text, *CineRows(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append); Text.Reset(); }
		}
	}
#else
	(void)Keyed; (void)Gone;
#endif
	bPictured = true;
	PicturedAt = Final.Location;
	PicturedRot = Final.Rotation;
	PicturedFov = Final.FOV;
	PicturedLine = D->FramingLine();
}

AActor* ULGCameraGuard::SilentSubject(const ALGChapterDirector* D, const FMinimalViewInfo& POV) const
{
	TArray<AActor*> Bodies;
	D->SceneBodies(Bodies);
	AActor* Best = nullptr;
	float BestCos = FMath::Cos(FMath::DegreesToRadians(25.f));
	for (AActor* A : Bodies)
	{
		FVector H, C;
		float Ht;
		const ALGEnemy* Foe = Cast<ALGEnemy>(A);
		if (A->IsHidden() || (Foe && Foe->IsDead()) || !LGUE3::BodyPoints(A, H, C, Ht)) continue;
		auto In = [&](const FVector& P) { FVector2D S; return LGUE3::Project(P, POV.Location, POV.Rotation, POV.FOV, Aspect(), S) && FMath::Abs(S.X) < 1.f && FMath::Abs(S.Y) < 1.f; };
		const FVector To = C - POV.Location;
		if (!LGCore::SceneLens::MayBeSubject(true, In(H) || In(C), D->StillBelow(A), static_cast<float>(To.Size()))) continue;
		const float Cos = FVector::DotProduct(To.GetSafeNormal(), POV.Rotation.Vector());
		if (Cos > BestCos) { BestCos = Cos; Best = A; }
	}
	return Best;
}

void ULGCameraGuard::SilentLamp(ALGCharacter* Arin, const ALGChapterDirector* D, AActor* Of, const FMinimalViewInfo& POV, float Dt)
{
	namespace SL = LGCore::SceneLens;
	FVector H, C;
	float Ht = 180.f, Lux = SL::LampNone;
	AActor* On = Of;
	const bool bStill = CVarSilenceLamp.GetValueOnGameThread() != 0;
	if (bStill)
	{
		// (a line's own picture held over the silence: its lamp too, where it stands)
		if (!D->FramingLine() && R36HoldLeft > 0.f && !R36ShotText.IsEmpty()) return;
		AActor* Who = nullptr;
		Lux = D->ShotLamp(R36KeyedText, R36KeyedOk, Who);
		if (Lux == SL::LampLeave) return;
		if (Who && Lux != SL::LampNone)
		{
			FVector2D S;
			if (InDrumyard(Arin->GetWorld())) { On = Who; Lux = SL::TalkLux; }
			else if (LGUE3::BodyPoints(Who, H, C, Ht) && LGUE3::Project(H, POV.Location, POV.Rotation, POV.FOV, Aspect(), S) && FMath::Abs(S.X) < 1.f && FMath::Abs(S.Y) < 1.f) On = Who;
		}
	}
	if (On && Lux != 0.f && LGUE3::BodyPoints(On, H, C, Ht)) KeyLight(On, H, POV, Dt, Lux > 0.f ? Lux : SL::TalkLux);
	else if (Key) Key->SetActorHiddenInGame(true);
}

AActor* ULGCameraGuard::AxisSubject(const FVector& Lens, const FRotator& Rot) const
{
	// the body the keyed shot looks at: within 25 degrees of its axis and 30 m, the nearest to the axis
	const UWorld* W = CameraOwner ? CameraOwner->GetWorld() : nullptr;
	if (!W) return nullptr;
	TArray<AActor*> Bodies;
	if (APawn* P = UGameplayStatics::GetPlayerPawn(W, 0)) Bodies.Add(P);
	for (TActorIterator<ALGEnemy> It(const_cast<UWorld*>(W)); It; ++It) if (!It->IsHidden() && !It->IsDead()) Bodies.Add(*It);
	for (TActorIterator<ASkeletalMeshActor> It(const_cast<UWorld*>(W)); It; ++It) if (!It->IsHidden()) Bodies.Add(*It);
	AActor* Best = nullptr;
	float BestCos = FMath::Cos(FMath::DegreesToRadians(25.f));
	for (AActor* A : Bodies)
	{
		FVector H, C;
		float Ht;
		if (!LGUE3::BodyPoints(A, H, C, Ht)) continue;
		const FVector To = C - Lens;
		if (To.Size() > 3000.f || To.Size() < 1.f) continue;
		const float Cos = FVector::DotProduct(To.GetSafeNormal(), Rot.Vector());
		if (Cos > BestCos) { BestCos = Cos; Best = A; }
	}
	return Best;
}

void ULGCameraGuard::Cine(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	FVector L0 = POV.Location;
	const FVector KeyedAt = L0;
	const FRotator R0 = POV.Rotation;
	// a cut: the keyed lens jumped (a move within a shot is a slow dolly)
	// (a cut can take two frames to settle: a "shot" under 0.15 s is the same cut)
	// (a new scene forgets the last one's narration view)
	if (!bWasCine) NarrLine = nullptr;
	const bool bJump = !bWasCine || FVector::Dist(L0, LastKeyLoc) > 60.f + 900.f * Dt || FMath::Abs(FRotator::NormalizeAxis(R0.Yaw - LastKeyRot.Yaw)) > 25.f || FMath::Abs(R0.Pitch - LastKeyRot.Pitch) > 20.f;
	const bool bCut = bJump && !(bWasCine && ShotAge < 0.15f);
	bCineCutNow |= bJump;
	bWasCine = true;
	LastKeyLoc = L0;
	LastKeyRot = R0;
	if (bCut)
	{
		// (what a shot hid stays hidden for the rest of the scene: restored on the cut, the burned log and the
		// briars came back for the next shot's first frames)
		if (!LGUE3::R8On()) RestoreCine();
		++ShotIndex;
		ShotAge = 0.f;
		FLGCamStats::FShot S;
		S.Scene = D->GetCutName();
		S.Index = ShotIndex;
		S.Start = static_cast<float>(Clock);
		Numbers.Shots.Add(S);
	}
	ShotAge += Dt;
	if (Numbers.Shots.Num()) Numbers.Shots.Last().Length = ShotAge;
	// a shot of the fire that speaks (near, in the middle of the picture, nobody with a body speaking) stays as it was
	// framed. The rules below took what stands under and behind it for props crowding the lens, a block within 3 m over a tenth
	// of the picture: the altar's stand, the floor of the shrine and the temple's gate, and left a fire hanging in the air
	if (const FLGLine* Said = D->FramingLine(); !(Said && LGUE3::SpeakerBody(W, Said->Speaker)) && ULGLivingFire::InShot(W, L0, R0))
	{
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		if (Key) Key->SetActorHiddenInGame(true);
		return;
	}

	// a lens riding through a prop (r5: a barrel under the Chapter II card): a small prop within 1.5 m in front
	// of the lens, seen back from 6 m out, puts the keyed lens out in front of it
	if (LGUE3::R6On())
	{
		const FVector Fwd = R0.Vector();
		FHitResult Hit;
		if (WorldBetween(W, L0 + Fwd * 600.f, L0, 0.f, { Arin }, &Hit) && FVector::Dist(Hit.ImpactPoint, L0) < 150.f)
			if (const UPrimitiveComponent* C = Hit.GetComponent(); C && C->Bounds.SphereRadius < 300.f)
			{
				POV.Location = L0 = Hit.ImpactPoint + Fwd * 30.f;
				bR6FixFrame = true;
			}
	}
	const FLGLine* Line = D->FramingLine();
	AActor* Speaker = Line ? LGUE3::SpeakerBody(W, Line->Speaker) : nullptr;
	// (a shot that is held or kept stands where it was keyed: not put out before a thing near the lens either)
	if (!Speaker && (D->HoldsShots() || (Line && (Line->bWide || KeepsOwnShot(Line, Speaker))))) POV.Location = L0 = KeyedAt;
	// (parts 8 to 10): a voice with no body over a shot that is of what the line is about (data: "wide"): the keyed
	// shot is kept, not turned to whoever stands nearest
	// (SK-03: and a "keyed" one: the whetstone's line over father, son and the Captain's axe)
	if (!Speaker && Line && (Line->bWide || KeepsOwnShot(Line, Speaker)))
	{
		KeptLamp(Arin, Line, POV, Dt);
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		bR6FixFrame = true;
		return;
	}
	// (the closing narration over a bearded man standing, read as the dead father): a narrator's line
	// in a scene where the father lies on the ground: a wide low shot of the two of them, Arin standing over him
	// (the view chosen once for the line and held: re-testing each frame flickered between it and the keyed shot)
	// (a frame of bare rock as the scene ended: the narration's view held to the scene's end too)
	if (!Speaker && ((Line && Line->Speaker.IsEmpty() && Line == NarrLine) || (!Line && NarrLine && D->GetCutName() == TEXT("LS_C1_Awakening"))))
	{
		POV.Location = NarrLens;
		POV.Rotation = NarrRot;
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		bR6FixFrame = true;
		return;
	}
	// (on the phone the closing line still showed Arin standing alone): the shot no longer depends on
	// finding his body or a clear side. Where he lies: his body if it is found lying, else the village well (the stage lays
	// him there); the first clear side of six, else the first side anyway
	if (!Speaker && Line && Line->Speaker.IsEmpty() && D->GetCutName() == TEXT("LS_C1_Awakening"))
	{
		FVector FC = FVector::ZeroVector, FH = FVector::ZeroVector;
		bool bHave = false;
		AActor* Fallen = LGUE3::SpeakerBody(W, TEXT("Father"));
		float FHt = 180.f;
		if (Fallen && LGUE3::BodyPoints(Fallen, FH, FC, FHt) && FH.Z - Fallen->GetActorLocation().Z < 80.f) bHave = true;
		if (!bHave)
			if (const ALGGameMode* M = W->GetAuthGameMode<ALGGameMode>())
			{
				FC = M->GetWellWorld() + FVector(0.f, 0.f, 20.f);
				FH = FC;
				bHave = true;
			}
		if (bHave)
		{
			FVector AH3, AC3;
			float AHt3 = 180.f;
			LGUE3::BodyPoints(Arin, AH3, AC3, AHt3);
			const FVector Mid3 = (FC + AC3) * 0.5f;
			FVector Join3 = AC3 - FC;
			Join3.Z = 0.f;
			if (Join3.SizeSquared() < 100.f) Join3 = FVector(1.f, 0.f, 0.f);
			const FVector Side3 = FVector::CrossProduct(Join3.GetSafeNormal(), FVector::UpVector);
			// (Arin cut at the waist as he knelt: 5.6 m out, 1.6 m up, aimed 40 cm over the midpoint)
			// (the phone: Arin's head above the frame as he rose: 7 m out, aimed 70 cm over the midpoint)
			const FVector Base = FVector(Mid3.X, Mid3.Y, FMath::Min(FH.Z, AC3.Z) + 160.f);
			FVector Pick = Base + Side3 * 700.f;
			for (const float Yaw : { 0.f, 180.f, 35.f, -35.f, 145.f, -145.f })
			{
				const FVector Lens = Base + Side3.RotateAngleAxis(Yaw, FVector::UpVector) * 700.f;
				if (!WorldBetween(W, Lens, FC, 8.f, { Fallen, Arin }) && !WorldBetween(W, Lens, AC3, 8.f, { Fallen, Arin })) { Pick = Lens; break; }
			}
			POV.Location = Pick;
			POV.Rotation = (Mid3 + FVector(0.f, 0.f, 70.f) - Pick).Rotation();
			POV.Rotation.Roll = 0.f;
			NarrLine = Line;
			NarrLens = POV.Location;
			NarrRot = POV.Rotation;
			Shift = FVector::ZeroVector;
			Turn = FQuat::Identity;
			bR6FixFrame = true;
			return;
		}
	}
	// (the second reading, 2 and 3): nobody seen here speaks: the shot keyed for the scene stands where it is and as it is turned.
	// The repairs below are for a speaker's face. In a silence they took whoever stood nearest the axis for the one the shot is of (a
	// cow, a neighbour in the lane, two backs) or, with nobody near it, the first of the scene's people, Mardun under his ice
	if (!Speaker && LGUE3::On() && CVarKeyedStands.GetValueOnGameThread() != 0)
	{
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		LastSubject.Reset();
		AActor* Of = SilentSubject(D, POV);
		if (LGUE3::R7On()) ClearCineView(Arin, Of, POV, true);
		if (LGUE3::R8On()) ClearCineViewR8(Arin, Of, POV);
		if (LGUE3::R9On()) CineR9(Arin, Of, nullptr, bCut, Dt, POV, true);
		if (D->HoldsShots() && FVector::Dist(POV.Location, KeyedAt) > LGCore::SceneLens::StandsCm + 1.f) POV.Location = KeyedAt;   // (nor lifted)
		SilentLamp(Arin, D, Of, POV, Dt);
		return;
	}
	AActor* Subject = Speaker ? Speaker : AxisSubject(L0, R0);
	// (a narrator over a scene with its own people, Mardun rising: they are what the shot is of)
	if (!Subject)
		for (const TWeakObjectPtr<AActor>& P : D->GetCutActors())
			if (P.IsValid() && !P->IsHidden()) { Subject = P.Get(); break; }
	if (!LGUE3::On() || !Subject)
	{
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		if (Key) Key->SetActorHiddenInGame(true);
		// (a shot of no one still keeps its lens out of props: the Chapter II card over a barrel)
		if (LGUE3::R7On()) ClearCineView(Arin, nullptr, POV);
		if (LGUE3::R8On()) ClearCineViewR8(Arin, nullptr, POV);
		if (LGUE3::R9On()) CineR9(Arin, nullptr, nullptr, bCut, Dt, POV);
		return;
	}
	FVector H, C;
	float Ht = 180.f;
	LGUE3::BodyPoints(Subject, H, C, Ht);
	// (the father dying in the snow seen from above for 12 s): a speaker lying down (eyes under 80 cm
	// over his body's root) keeps the keyed shot, low beside him: every repair below (the clear line to his head past Arin
	// kneeling over him, the face side) climbed over him
	// (Arin's root is his capsule's middle, his eyes about 75 cm over it standing: he is lying only with his head
	// within 55 cm of his body's lowest point, as the shot grammar judges it. Standing and speaking a keyed line he was
	// taken for the father lying down, and with no lying axis the lens went 55 cm over his head, looking straight down)
	const FBox SpeakerBox = Speaker == Arin ? LGUE3::BodyBox(Speaker) : FBox(ForceInit);
	const bool bSpeakerLying = Speaker && (Speaker == Arin ? SpeakerBox.IsValid && H.Z - SpeakerBox.Min.Z < 55.f : H.Z - Speaker->GetActorLocation().Z < 80.f);
	if (bSpeakerLying)
	{
		Shift = FVector::ZeroVector;
		Turn = FQuat::Identity;
		if (Key) Key->SetActorHiddenInGame(true);
		// ("a boot and a blade" for his lines): the keyed shot is fixed in the world, and he
		// lies wherever the raid ended (face down as often as not). A low two-shot from where they are: 2.6 m out from
		// between his head and Arin's, square to the line joining them, 70 cm over his head, looking at the two of them;
		// the first of six sides with a clear line to both heads
		FVector AH2, AC2;
		float AHt2 = 180.f;
		LGUE3::BodyPoints(Arin, AH2, AC2, AHt2);
		// (Arin's arm and blade blurred across the foreground: the lens's base nearer the father, a
		// little higher, so Arin stands beyond him, not in front of the lens)
		const FVector Mid = FMath::Lerp(H, AH2, 0.3f);
		FVector Join = AH2 - H;
		Join.Z = 0.f;
		if (Join.SizeSquared() < 100.f) Join = FVector(1.f, 0.f, 0.f);
		const FVector Side = FVector::CrossProduct(Join.GetSafeNormal(), FVector::UpVector);
		// (his first line upside down, unreadable): a profile, no roll: the lens 1.7 m out from his
		// head across his body (on the side away from Arin), 40 cm toward his feet and 55 cm up, looking at his head; the
		// first of five clear places
		{
			FVector Axis = FVector::ZeroVector;
			if (const USkeletalMeshComponent* SK = Speaker->FindComponentByClass<USkeletalMeshComponent>(); SK && SK->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
				Axis = SK->GetBoneLocation(TEXT("pelvis")) - H;
			Axis.Z = 0.f;
			if (Axis.SizeSquared() < 100.f) { Axis = H - AH2; Axis.Z = 0.f; }
			Axis = Axis.GetSafeNormal();
			FVector Across = FVector::CrossProduct(Axis, FVector::UpVector);
			if (FVector::DotProduct(Across, AH2 - H) > 0.f) Across = -Across;
			// (the phone: no place tested clear and the keyed shot, his crown and Arin's boot, stood: the first
			// place then, whatever the test says)
			FVector Pick = H + Across * 170.f + Axis * 40.f + FVector(0.f, 0.f, 55.f);
			for (const float Yaw : { 0.f, 25.f, -25.f, 50.f, -50.f })
			{
				const FVector Lens = H + Across.RotateAngleAxis(Yaw, FVector::UpVector) * 170.f + Axis * 40.f + FVector(0.f, 0.f, 55.f);
				if (!WorldBetween(W, Lens, H, 6.f, { Speaker, Arin })) { Pick = Lens; break; }
			}
			POV.Location = Pick;
			POV.Rotation = (H - Pick).Rotation();
			POV.Rotation.Roll = 0.f;
		}
		// (a close-up on "(line)"): his last line, his face seen from in front of it when
		// it is turned up or aside, 95 cm out and 25 cm over his eyes; a face to the ground keeps the two-shot
		if (Line && Line->Text.Contains(TEXT("still my son")))
		{
			FVector Eye, Face;
			float EyeScale = 1.f;
			if (LGUE3::EyePoint(Speaker, Eye, Face, EyeScale) && Face.Z > -0.4f)
			{
				FVector Out = Face;
				Out.Z = FMath::Max(Out.Z, 0.25f);
				Out = Out.GetSafeNormal();
				const FVector Lens = Eye + Out * 95.f + FVector(0.f, 0.f, 25.f);
				if (!WorldBetween(W, Lens, Eye, 4.f, { Speaker }))
				{
					POV.Location = Lens;
					POV.Rotation = (Eye - Lens).Rotation();
					// (underlit, his mouth under the subtitle bar): the scenes' key light on his face
					KeyLight(Speaker, Eye, POV, Dt);
					// (his face turned 90 degrees and cut at the right edge): the view turned about its
					// own axis so the crown of his head is up on the screen, the face centred
					if (const USkeletalMeshComponent* SK = Speaker->FindComponentByClass<USkeletalMeshComponent>())
						if (SK->GetBoneIndex(TEXT("head")) != INDEX_NONE && SK->GetBoneIndex(TEXT("neck_01")) != INDEX_NONE)
						{
							const FVector Crown = (SK->GetBoneLocation(TEXT("head")) - SK->GetBoneLocation(TEXT("neck_01"))).GetSafeNormal();
							// (aimed 14 cm toward his chin: his eyes and mouth above the bottom bar)
							const FVector Aim = Eye - Crown * 14.f;
							const FVector View = (Aim - Lens).GetSafeNormal();
							const FVector Up = (Crown - View * FVector::DotProduct(Crown, View)).GetSafeNormal();
							if (!Up.IsNearlyZero())
							{
								POV.Rotation = FRotationMatrix::MakeFromXZ(View, Up).Rotator();
								LGUE3::GSceneRollAllowed = true;
								bR6FixFrame = true;
								return;
							}
						}
				}
			}
		}
		POV.Rotation.Roll = 0.f;
		bR6FixFrame = true;
		return;
	}
	// (a head under the ice or the ground, Mardun before he has risen: nothing to frame yet, the keyed shot stands)
	FHitResult Over;
	// (Saska's head under the Rimegorge's overhang "was under the ground", so her last lines kept the keyed shot
	// of Arin's back, her out of the frame, for 10 s: for her the rule needs the keyed lens not to see her head; the other
	// speakers keep round 8's rule, whose keyed shots under the cabins' eaves are the better ones)
	const bool bR9Saska = LGUE3::R9On() && Line && Line->Speaker == TEXT("Saska");
	if (WorldBetween(W, H + FVector(0.f, 0.f, 2000.f), H, 0.f, { Subject, Arin }, &Over) && Over.ImpactNormal.Z > 0.7f && Over.ImpactPoint.Z < H.Z + 120.f
		&& (!bR9Saska || WorldBetween(W, L0, H, 0.f, { Subject, Arin })))
	{
		// (but the lens looks at the ice where it will break, not at the empty sky the keyed shot waits on)
		const FVector Spot = Over.ImpactPoint + FVector(0.f, 0.f, 60.f);
		FVector2D S;
		const bool bIn = LGUE3::Project(Spot, L0, R0, POV.FOV, Aspect(), S) && FMath::Abs(S.X) < 0.8f && FMath::Abs(S.Y) < 0.6f;
		Shift = FVector::ZeroVector;
		const FRotator Look = (Spot - L0).Rotation();
		const FQuat Want = bIn ? FQuat::Identity : FRotator(Look.Pitch, Look.Yaw, 0.f).Quaternion() * R0.Quaternion().Inverse();
		Turn = bCut || LastSubject.Get() != Subject ? Want : FQuat::Slerp(Turn, Want, Damp(0.18f, Dt));
		LastSubject = Subject;
		POV.Rotation = (Turn * R0.Quaternion()).Rotator();
		if (Key) Key->SetActorHiddenInGame(true);
		// (the keyed shot keeps its framing, but not a carried brand or a prop in front of the lens: Father's
		// last line under the eaves had a big flat blade over it)
		if (LGUE3::R9On()) CineR9(Arin, Subject, Speaker, bCut, Dt, POV, true);
		return;
	}
	const bool bGiant = Ht > 400.f;
	const bool bArinSubject = Subject == Arin;
	FVector AH, AC;
	float AHt;
	LGUE3::BodyPoints(Arin, AH, AC, AHt);
	const float Asp = Aspect();
	// the frame the letterbox leaves (the bars are 92 px of 720 top and bottom)
	const float VMax = 0.66f, HMax = 0.86f;
	auto InFrame = [&](const FVector& P, const FVector& Lens, const FRotator& Rot)
	{
		FVector2D S;
		return LGUE3::Project(P, Lens, Rot, POV.FOV, Asp, S) && FMath::Abs(S.X) < HMax && FMath::Abs(S.Y) < VMax;
	};
	const FVector Aim = FMath::Lerp(C, H, 0.65f);
	FVector L = L0;
	FRotator R = R0;
	// 1. not inside a face: at least 1.5 m from the head (a tall body three quarters of its height, a giant most of it;
	//    nearer, the face filled the frame soft and the head was cut by the letterbox)
	const float MinD = bGiant ? Ht * 0.8f : FMath::Max(150.f, Ht * 0.75f);
	FVector Away = L - H;
	if (Away.Size() < 1.f) Away = -R0.Vector();
	if (Away.Size() < MinD) L = H + Away.GetSafeNormal() * MinD;
	// 2. a speaker far off is brought in to ~7 m (a wide shot of a speaking man reads as nobody)
	if (Speaker && !bGiant && FVector::Dist(L, H) > 1500.f && !Speaker->FindComponentByClass<ULGBossLook>()) L = H + (L - H).GetSafeNormal() * 700.f;
	// 3. Arin's head crowding the lens in a shot of someone else: the lens steps aside until it is 1.1 m from his head
	//    and 0.45 m off the line to the subject
	if (!bArinSubject)
	{
		auto Crowded = [&](const FVector& Lens)
		{
			FVector P, Q;
			FMath::SegmentDistToSegmentSafe(Lens, Lens + (H - Lens) * 0.7f, AH, AH, P, Q);
			return FVector::Dist(Lens, AH) < 110.f || FVector::Dist(P, Q) < 45.f;
		};
		if (Crowded(L))
		{
			const FVector Dir = (H - L).GetSafeNormal();
			FVector Side = (L - AH) - Dir * FVector::DotProduct(L - AH, Dir);
			if (Side.SizeSquared() < 4.f) Side = FVector::CrossProduct(Dir, FVector::UpVector);
			Side = Side.GetSafeNormal();
			const FVector From = L;
			for (int32 K = 1; K <= 10 && Crowded(L); ++K) L = From + Side * (18.f * K) + FVector(0.f, 0.f, 4.f * K);
		}
	}
	// 4. nothing between the head and the lens: the lens comes in front of the first thing in the way; if that leaves
	//    it in the speaker's face, it looks for a clear side round the speaker at the shot's distance
	{
		TArray<const AActor*> Ignore = { Subject, Arin };
		FHitResult Hit;
		const FVector Dir = (L - H).GetSafeNormal();
		const float Len = FVector::Dist(L, H);
		const float MinOk = bGiant ? Ht * 0.6f : 130.f;
		if (WorldBetween(W, H + Dir * 15.f, L, 12.f, Ignore, &Hit))
		{
			const float Free = FMath::Max(0.f, Hit.Time * (Len - 15.f) + 15.f - 25.f);
			if (Free >= MinOk) L = H + Dir * Free;
			else
			{
				float Best = -1e9f;
				FVector BestL = H + Dir * FMath::Max(Free, 40.f);
				const float Want = FMath::Clamp(Len, MinOk + 40.f, bGiant ? Ht * 2.5f : 450.f);
				for (float Up : { 0.f, 18.f, 36.f })
					for (float Yaw : { 30.f, -30.f, 60.f, -60.f, 95.f, -95.f, 135.f, -135.f, 180.f, 0.f })
					{
						const FRotator Base = Dir.Rotation();
						const FVector D2 = FRotator(Base.Pitch + Up, Base.Yaw + Yaw, 0.f).Vector();
						FHitResult H2;
						const float F = WorldBetween(W, H + D2 * 15.f, H + D2 * Want, 12.f, Ignore, &H2) ? FMath::Max(0.f, H2.Time * (Want - 15.f) + 15.f - 25.f) : Want;
						const float S = FMath::Min(F, Want) - 0.8f * FMath::Abs(Yaw) - 0.8f * Up;
						if (S > Best) { Best = S; BestL = H + D2 * F; }
					}
				L = BestL;
			}
		}
	}
	// 5. the speaker's head inside the letterboxed frame (keeping the keyed composition when it already is)
	if (!InFrame(H, L, R) || FVector::Dist(L, L0) > 30.f)
	{
		const FRotator Look = (Aim - L).Rotation();
		R = InFrame(H, L, R) ? R : FRotator(Look.Pitch, Look.Yaw, 0.f);
		// and the keyed subject too where both fit
		if (Speaker)
			if (AActor* Shot = AxisSubject(L0, R0); Shot && Shot != Subject)
			{
				FVector SH, SC;
				float SHt;
				if (LGUE3::BodyPoints(Shot, SH, SC, SHt))
				{
					const FRotator Both = ((Aim + FMath::Lerp(SC, SH, 0.65f)) * 0.5f - L).Rotation();
					if (InFrame(H, L, Both) && InFrame(SH, L, Both)) R = FRotator(Both.Pitch, Both.Yaw, 0.f);
				}
			}
	}
	// the speaker's face as a player sees it. When the view so far leaves it turned away (r5: Father and Fenk
	// from behind, Saska under a hut floor), behind the speaker's own raised arm (Arin's in 3 of his 4 Saska shots), a
	// body or the world, out of the frame or tiny, the lens moves round to the face side (FaceView: an orbit round the
	// eyes, searched on the cut and again when the held view loses the face for 0.3 s)
	if (LGUE3::R6On() && Speaker)
	{
		if (bCut || FaceFor.Get() != Speaker) { bFaceView = false; FaceBadFor = 0.f; }
		FMinimalViewInfo V = POV;
		V.Location = L;
		V.Rotation = R;
		TArray<const AActor*> Others;
		if (Speaker != Arin) Others.Add(Arin);
		for (const TWeakObjectPtr<AActor>& P : D->GetCutActors()) if (P.IsValid() && P.Get() != Speaker) Others.Add(P.Get());
		const LGUE3::FFaceSeen F = LGUE3::FaceSeen(W, Speaker, V, Aspect(), Others);
		const bool bOk = F.bIn && F.bToward && F.bWorldClear && F.bBodiesClear && F.bArmClear && F.bBig && (F.bTopIn || !LGUE3::R7On());
		if (!bOk || bFaceView)
		{
			FaceBadFor = bOk ? 0.f : FaceBadFor + Dt;
			FVector FL;
			FRotator FR;
			// (and the shot grammar films the line after this (R36SpeakerShot): the view held here is on the screen in
			// no frame. The look on the cut stays: the side of the line a scene is filmed from starts from it, and the
			// props round it are put away)
			const bool bAgain = FaceBadFor > 0.3f && (!ALGEnemy::R36Combat() || CVarFaceAgain.GetValueOnGameThread() != 0);
			if (FaceView(Arin, Speaker, V, !bFaceView || bAgain, FL, FR))
			{
				L = FL;
				R = FR;
				bR6FixFrame = true;
				if (FaceBadFor > 0.3f) FaceBadFor = 0.f;
			}
		}
	}
	// eased within a shot, snapped on a cut, the subject change or a correction that must hold the lens out of rock
	const FVector WantShift = L - L0;
	const FQuat WantTurn = R.Quaternion() * R0.Quaternion().Inverse();
	const bool bSnap = bCut || LastSubject.Get() != Subject;
	LastSubject = Subject;
	if (bSnap) { Shift = WantShift; Turn = WantTurn; }
	else
	{
		const float A = Damp(0.18f, Dt);
		Shift += (WantShift - Shift) * A;
		Turn = FQuat::Slerp(Turn, WantTurn, A);
		// (an eased lens still behind the blocker is no good: hold it in front)
		if (WorldBetween(W, H, L0 + Shift, 6.f, { Subject, Arin })) Shift = WantShift;
	}
	POV.Location = L0 + Shift;
	POV.Rotation = (Turn * R0.Quaternion()).Rotator();
	if (!Shift.IsNearlyZero(1.f) || !Turn.Equals(FQuat::Identity, 1e-3f))
		if (Numbers.Shots.Num()) Numbers.Shots.Last().Fixed += Dt;
	// the keyed depth of field focused on the subject's eyes (r5: Father's key line over blurred fur, the end on
	// a blurred close-up of Arin)
	if (LGUE3::R6On() && POV.PostProcessSettings.bOverride_DepthOfFieldFocalDistance)
	{
		FVector E, Fc;
		float Sc;
		if (LGUE3::EyePoint(Subject, E, Fc, Sc))
		{
			POV.PostProcessSettings.DepthOfFieldFocalDistance = FVector::Dist(POV.Location, E);
			bR6FixFrame = true;
		}
	}
	if (LGUE3::R7On()) ClearCineView(Arin, Subject, POV);
	if (LGUE3::R8On()) ClearCineViewR8(Arin, Subject, POV);
	if (LGUE3::R9On()) CineR9(Arin, Subject, Speaker, bCut, Dt, POV);
	if (Speaker) KeyLight(Subject, H, POV, Dt);
	else SilentLamp(Arin, D, Subject, POV, Dt);
}

static TAutoConsoleVariable<int32> CVarKeepKeyed(TEXT("lg.KeepKeyed"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-03): a line marked \"keyed\" whose speaker has no body in the scene (the storyteller's above all) keeps the shot keyed for it, as a \"wide\" one does; no medium shot of Arin in its place. 0: as before"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHearthStays(TEXT("lg.HearthStays"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-05): a ring of stones with a fire in it is never put away for a scene's lens, and its fire only within 1.2 m of it (the mother's hearth was an empty floor). 0: as before"), ECVF_Default);

bool ULGCameraGuard::KeepsOwnShot(const FLGLine* Line, const AActor* SpeakerBody)
{
	return Line && CVarKeepKeyed.GetValueOnGameThread() != 0 && LGCore::SceneLens::KeepsOwnShot(Line->bKeyed, Line->bWide, SpeakerBody != nullptr);
}

// SK-05: a mesh the rules that clear a scene's lens leave where it is, whatever it covers (the hearth is what the shot is of)
static bool HearthStays(const UPrimitiveComponent* C)
{
	const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C);
	return M && M->GetStaticMesh() && CVarHearthStays.GetValueOnGameThread() != 0 && LGCore::SceneLens::StaysInScene(TCHAR_TO_UTF8(*M->GetStaticMesh()->GetName().ToLower()));
}

void ULGCameraGuard::CineR9(ALGCharacter* Arin, AActor* Subject, AActor* Speaker, bool bCut, float Dt, FMinimalViewInfo& POV, bool bKeyed)
{
	UWorld* W = Arin->GetWorld();
	const ALGGameMode* Mode = W->GetAuthGameMode<ALGGameMode>();
	ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
	static const bool bDbg = FParse::Param(LGLaunch::Line(), TEXT("devCamDebug"));
	auto HideC = [&](UPrimitiveComponent* C) { if (C && !C->bHiddenInGame && !Stays(C)) { PutAway(C, -1, C->Bounds.GetBox()); C->SetHiddenInGame(true); CineHidden.Add(C); bR6FixFrame = true; } };
	auto BigMesh = [](const UPrimitiveComponent* C)
	{
		if (!C || C->Bounds.SphereRadius > 1200.f || HearthStays(C)) return true;
		const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C);
		const FString N = M && M->GetStaticMesh() ? M->GetStaticMesh()->GetName().ToLower() : FString();
		for (const TCHAR* K : { TEXT("cabin"), TEXT("hut"), TEXT("house"), TEXT("terrain"), TEXT("landscape"), TEXT("cliff"), TEXT("wall"), TEXT("floor"), TEXT("ground"), TEXT("roof"), TEXT("tent"), TEXT("hill"), TEXT("embankment"), TEXT("sky") })
			if (N.Contains(K)) return true;
		return false;
	};
	if (bCut || R9HoldFor.Get() != Speaker || R9HoldShot != ShotIndex) { bR9Hold = false; R9HoldShot = ShotIndex; R9HoldFor = Speaker; R9Lift = 0.f; bR9NoLift = false; }
	// 0. a shot of no one (a chapter card) whose lens rides close over a big mesh: the cabin's barrels and its cart's hub
	//    and shaft filled the Chapter II card's lower left and the space under its title at 0.5-2.5 s (cabin_0, 2.9 m
	//    off, a mesh too big to hide): the lens rises until the middle of the frame is clear within 4.2 m, and stays up
	// (of no one: none of the scene's people is there, not one of them out of the picture)
	bool bNoOne = !Subject && !Speaker;
	if (bNoOne && D) for (const TWeakObjectPtr<AActor>& P : D->GetCutActors()) if (P.IsValid() && !P->IsHidden()) bNoOne = false;
	if (bNoOne)
	{
		const float LiftWas = R9Lift;
		auto Blocked = [&](const FVector& L)
		{
			int32 N = 0;
			const FRotationMatrix M(POV.Rotation);
			for (const FVector2D& O : { FVector2D(0.f, 0.f), FVector2D(-0.35f, -0.2f), FVector2D(0.35f, -0.2f), FVector2D(-0.35f, 0.25f), FVector2D(0.35f, 0.25f), FVector2D(0.f, 0.3f) })
			{
				const FVector Dir = (M.GetUnitAxis(EAxis::X) + M.GetUnitAxis(EAxis::Y) * O.X + M.GetUnitAxis(EAxis::Z) * O.Y).GetSafeNormal();
				FHitResult Hit;
				if (WorldBetween(W, L, L + Dir * 420.f, 0.f, { Arin }, &Hit) && Hit.GetComponent() && Hit.GetComponent()->Bounds.SphereRadius < 5000.f) ++N;
			}
			return N;
		};
		// (on the cut: a building's box over half the frame within 3.5 m of the lens lifts it 1.5 m at once: the card's rays
		// pass between the cabin's barrels)
		if (bCut && R9Lift < 150.f)
			for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			{
				const UStaticMeshComponent* M = *It;
				if (!M || M->GetWorld() != W || !M->IsRegistered() || !M->IsVisible() || M->bHiddenInGame || !M->GetStaticMesh()) continue;
				const FBoxSphereBounds& B = M->Bounds;
				if (B.SphereRadius > 1500.f || B.SphereRadius < 150.f || FMath::Sqrt(B.GetBox().ComputeSquaredDistanceToPoint(POV.Location)) > 350.f) continue;
				const FString N = M->GetStaticMesh()->GetName().ToLower();
				if (!(N.Contains(TEXT("cabin")) || N.Contains(TEXT("hut")) || N.Contains(TEXT("house")))) continue;
				const FBox Bx = B.GetBox();
				FVector2D Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
				int32 Front = 0;
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector P(K & 1 ? Bx.Max.X : Bx.Min.X, K & 2 ? Bx.Max.Y : Bx.Min.Y, K & 4 ? Bx.Max.Z : Bx.Min.Z);
					FVector2D Sp;
					if (!LGUE3::Project(P, POV.Location, POV.Rotation, POV.FOV, Aspect(), Sp)) continue;
					++Front;
					Lo = FVector2D(FMath::Min(Lo.X, Sp.X), FMath::Min(Lo.Y, Sp.Y));
					Hi = FVector2D(FMath::Max(Hi.X, Sp.X), FMath::Max(Hi.Y, Sp.Y));
				}
				const float Area = Front >= 2 ? FMath::Max(0.f, FMath::Min(Hi.X, 1.f) - FMath::Max(Lo.X, -1.f)) * FMath::Max(0.f, FMath::Min(Hi.Y, 1.f) - FMath::Max(Lo.Y, -1.f)) / 4.f : 0.f;
				if (Area > 0.5f) { R9Lift = 150.f; break; }
			}
		if (bR9NoLift) R9Lift = 0.f;
		else if (Blocked(POV.Location + FVector(0.f, 0.f, R9Lift)) >= 2)
			for (float Up = R9Lift + 50.f; Up <= 300.f; Up += 50.f)
			{
				R9Lift = Up;
				if (Blocked(POV.Location + FVector(0.f, 0.f, Up)) < 2) break;
			}
		// (the second reading, 4: and only when more can be seen from up there: over the lantern left in the snow the lens
		// went up a metre and a half because of a cabin beside it, and looked at a dark wall)
		if (R9Lift > LiftWas && CVarFreeViewStays.GetValueOnGameThread() != 0)
		{
			auto Free = [&](const FVector& L)
			{
				const FRotationMatrix M(POV.Rotation);
				const float TanH = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 5.f, 170.f)) * 0.5f), TanV = TanH / FMath::Max(0.1f, Aspect());
				int32 N = 0;
				for (int32 X = -3; X <= 3; ++X)
					for (int32 Y = -2; Y <= 2; ++Y)
					{
						const FVector Dir = (M.GetUnitAxis(EAxis::X) + M.GetUnitAxis(EAxis::Y) * (TanH * X * 0.3f) + M.GetUnitAxis(EAxis::Z) * (TanV * Y * 0.42f)).GetSafeNormal();
						FHitResult Hit;
						// (the ground a shot looks down on is no wall)
						if (!WorldBetween(W, L, L + Dir * 800.f, 0.f, { Arin }, &Hit) || Hit.ImpactNormal.Z > 0.7f) ++N;
					}
				return N / 35.f;
			};
			const float Low = Free(POV.Location), High = Free(POV.Location + FVector(0.f, 0.f, R9Lift));
			bR9NoLift = !LGCore::SceneLens::LiftHelps(Low, High);
			UE_LOG(LogLastGod, Log, TEXT("CamGuard lift scene %s shot %d: free %.2f as keyed, %.2f from %.0f cm up: %s"), D ? *D->GetCutName() : TEXT("-"), ShotIndex, Low, High, R9Lift, bR9NoLift ? TEXT("it stays down") : TEXT("lifted"));
			if (bR9NoLift) R9Lift = 0.f;
		}
		if (R9Lift > 0.f)
		{
			if (bDbg && bCut) UE_LOG(LogLastGod, Log, TEXT("CamDebug r9 cine: a shot of no one lifted %.0f cm"), R9Lift);
			POV.Location.Z += R9Lift;
			bR6FixFrame = true;
		}
	}
	TArray<const AActor*> Others;
	if (D) for (const TWeakObjectPtr<AActor>& P : D->GetCutActors()) if (P.IsValid() && P.Get() != Speaker) Others.Add(P.Get());
	if (Speaker != Arin) Others.Add(Arin);
	// 1. the speaker's face: in the frame, toward the lens, and no wall of snow or thorns right at the lens
	if (Speaker && !bKeyed)
	{
		const LGUE3::FFaceSeen F = LGUE3::FaceSeen(W, Speaker, POV, Aspect(), Others);
		FHitResult Wall;
		const bool bWall = WorldBetween(W, POV.Location, POV.Location + POV.Rotation.Vector() * 90.f, 0.f, { Arin, Speaker }, &Wall);
		if (bWall && !BigMesh(Wall.GetComponent())) HideC(Wall.GetComponent());
		const bool bBad = !F.bIn || !F.bToward || (bWall && BigMesh(Wall.GetComponent()));
		if (bBad || bR9Hold)
		{
			FVector FL;
			FRotator FR;
			if (FaceView(Arin, Speaker, POV, !bR9Hold, FL, FR))
			{
				if (bDbg && !bR9Hold) UE_LOG(LogLastGod, Log, TEXT("CamDebug r9 cine: %s shot %d face in %d toward %d (%.0f deg) wall %d -> face view"), *GetNameSafe(Speaker), ShotIndex, F.bIn, F.bToward, F.Angle, bWall);
				POV.Location = FL;
				POV.Rotation = FR;
				bR9Hold = true;
				bR6FixFrame = true;
			}
		}
	}
	// 2. no body part filling the frame: the lens at least 1.1 m from Arin's hands, head, chest, hips and feet and the
	//    subject's, dollied back along its own axis (the glove-and-grip inserts, fur and strap at 236.5 s)
	{
		float Near = 1e9f;
		for (const AActor* B : { static_cast<const AActor*>(Arin), static_cast<const AActor*>(Subject) })
		{
			const USkeletalMeshComponent* M = B ? (B == Arin ? Arin->GetMesh() : B->FindComponentByClass<USkeletalMeshComponent>()) : nullptr;
			if (!M) continue;
			for (const TCHAR* Bn : { TEXT("hand_r"), TEXT("hand_l"), TEXT("head"), TEXT("spine_03"), TEXT("spine_01"), TEXT("pelvis"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r") })
				if (M->GetBoneIndex(Bn) != INDEX_NONE) Near = FMath::Min(Near, static_cast<float>(FVector::Dist(M->GetBoneLocation(Bn), POV.Location)));
		}
		// (not a speaker's face shot whose face is in the frame: dollied back from a kneeling Arin, the lens rose over his
		// crown)
		bool bFaceShot = false;
		if (Speaker)
		{
			const LGUE3::FFaceSeen F2 = LGUE3::FaceSeen(W, Speaker, POV, Aspect(), Others);
			bFaceShot = F2.bIn && F2.bToward;
		}
		if (Near < 75.f && !bFaceShot && !bKeyed)
		{
			const FVector Back = -POV.Rotation.Vector();
			float Go = 110.f - Near;
			FHitResult Hit;
			if (WorldBetween(W, POV.Location, POV.Location + Back * Go, 10.f, { Arin, Subject }, &Hit)) Go = FMath::Max(0.f, Go * Hit.Time - 10.f);
			POV.Location += Back * Go;
			bR6FixFrame = true;
		}
	}
	// 3. not from the ankles looking up at the sky (between Saska's lines: up Arin's leg at the brand against black)
	{
		const AActor* B = Subject ? Subject : Arin;
		const FBox Box = LGUE3::BodyBox(B);
		if (!bKeyed && Box.IsValid && POV.Location.Z < Box.Min.Z + 45.f && POV.Rotation.Pitch > 12.f && FVector::Dist2D(POV.Location, Box.GetCenter()) < 400.f)
		{
			const FVector Look = POV.Location + POV.Rotation.Vector() * FMath::Max(150.f, static_cast<float>(FVector::Dist(POV.Location, Box.GetCenter())));
			FVector L = POV.Location;
			L.Z = Box.Min.Z + FMath::Max(100.f, static_cast<float>(Box.GetSize().Z) * 0.6f);
			if (!WorldBetween(W, POV.Location, L, 10.f, { Arin, Subject }))
			{
				POV.Location = L;
				POV.Rotation = (Look - L).Rotation();
				POV.Rotation.Roll = 0.f;
				bR6FixFrame = true;
			}
		}
	}
	// 4. Arin's carried brands kept out of the front of a shot of someone else: a brand nearer the lens than the subject's
	//    head by a metre, or within 1.7 m of it (a big flat blade over Father's last line, 125-130 s)
	if (Subject != Arin)
	{
		FVector SH, SC;
		float SHt = 180.f;
		const float SubD = Subject && LGUE3::BodyPoints(Subject, SH, SC, SHt) ? static_cast<float>(FVector::Dist(SH, POV.Location)) : 1e9f;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Arin);
		for (UStaticMeshComponent* M : Parts)
		{
			if (!M || !(M->GetName().StartsWith(TEXT("TetherBrand")) || M->GetName().StartsWith(TEXT("TetherEdgeMask"))) || M->bHiddenInGame) continue;
			FVector2D S;
			const float Dm = static_cast<float>(FVector::Dist(M->Bounds.Origin, POV.Location));
			// (they went out of his hands in every picture of the two of them. Only a blade over the face or the chest the
			// shot is of, or one right at the lens, is put away)
			if (CVarNothingVanishes.GetValueOnGameThread() != 0)
			{
				const FBoxSphereBounds& Bb = M->Bounds;
				const FBox Blade = Bb.GetBox();
				const FVector L = POV.Location;
				if (Dm > 60.f && !(SubD < 1e8f && (FMath::LineBoxIntersection(Blade, L, SH, SH - L) || FMath::LineBoxIntersection(Blade, L, SC, SC - L)))) continue;
			}
			if ((Dm < 170.f || Dm < SubD - 100.f) && LGUE3::Project(M->Bounds.Origin, POV.Location, POV.Rotation, POV.FOV, Aspect(), S) && FMath::Abs(S.X) < 1.2f && FMath::Abs(S.Y) < 1.2f) HideC(M);
		}
		// and any of his forearm gear (the coil's links, the wrap, the iron cuff, the fists and glove pieces, the
		// brands) that stands between the lens and the subject's face: rule 5 skips a pawn's parts, so a raised forearm
		// with its coil read as a bright orange object over Father's face
		FVector SE, SF;
		float SSc = 1.f;
		if (LGUE3::R11On() && Subject && LGUE3::EyePoint(Subject, SE, SF, SSc))
		{
			const float FaceR = 16.f * SSc;
			const FVector L = POV.Location;
			const float De = static_cast<float>(FVector::Dist(L, SE));
			TInlineComponentArray<UPrimitiveComponent*> Gear(Arin);
			for (UPrimitiveComponent* M : Gear)
			{
				if (!M || M->bHiddenInGame || !M->IsVisible() || M->IsA<USkeletalMeshComponent>()) continue;
				const FString N = M->GetName();
				if (!(N.StartsWith(TEXT("Tether")) || N.StartsWith(TEXT("Glove")))) continue;
				if (N.StartsWith(TEXT("TetherTrail")) || N.StartsWith(TEXT("TetherSparks"))) continue;
				// (its bounds as a sphere; nearer the lens than the face, and the line to the face through it)
				const FVector O = M->Bounds.Origin;
				const float R = FMath::Min(static_cast<float>(M->Bounds.SphereRadius), 60.f);
				if (FVector::Dist(L, O) - R > De) continue;
				if (FMath::PointDistToSegment(O, L, SE) < R + FaceR * 0.6f) HideC(M);
			}
		}
	}
	// 4b. a shot of no one looking steeply down at the floor near the lens (the wordless inserts at 116.5 and 126 s): it
	//    turns to Arin's chest
	if (!Speaker && !bKeyed && POV.Rotation.Pitch < -35.f)
	{
		FHitResult Floor;
		FVector AH, AC;
		float AHt;
		if (WorldBetween(W, POV.Location, POV.Location + POV.Rotation.Vector() * 260.f, 0.f, { Arin }, &Floor) && LGUE3::BodyPoints(Arin, AH, AC, AHt) && FVector::Dist(AC, POV.Location) > 120.f)
		{
			const FRotator Look = (FMath::Lerp(AC, AH, 0.5f) - POV.Location).Rotation();
			POV.Rotation = FRotator(Look.Pitch, Look.Yaw, 0.f);
			bR6FixFrame = true;
		}
	}
	// 5. props crowding the lens, many-instance ones included, from a tenth of the frame (the Chapter II card's barrel
	//    and the cart's shaft and hub under its title were under round 8's eighth)
	{
		const FVector L = POV.Location;
		FVector Eye = FVector::ZeroVector, Fc;
		float Sc = 1.f;
		const bool bEye = Subject && LGUE3::EyePoint(Subject, Eye, Fc, Sc);
		auto Covers = [&](const FBox& Box) -> float
		{
			FVector2D Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
			int32 Front = 0;
			for (int32 K = 0; K < 8; ++K)
			{
				const FVector P(K & 1 ? Box.Max.X : Box.Min.X, K & 2 ? Box.Max.Y : Box.Min.Y, K & 4 ? Box.Max.Z : Box.Min.Z);
				FVector2D S;
				if (!LGUE3::Project(P, L, POV.Rotation, POV.FOV, Aspect(), S)) continue;
				++Front;
				Lo = FVector2D(FMath::Min(Lo.X, S.X), FMath::Min(Lo.Y, S.Y));
				Hi = FVector2D(FMath::Max(Hi.X, S.X), FMath::Max(Hi.Y, S.Y));
			}
			if (Front < 2) return 0.f;
			Lo = FVector2D(FMath::Max(Lo.X, -1.f), FMath::Max(Lo.Y, -1.f));
			Hi = FVector2D(FMath::Min(Hi.X, 1.f), FMath::Min(Hi.Y, 1.f));
			return FMath::Max(0.f, Hi.X - Lo.X) * FMath::Max(0.f, Hi.Y - Lo.Y) / 4.f;
		};
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* M = *It;
			if (!M || M->GetWorld() != W || !M->IsRegistered() || !M->IsVisible() || M->bHiddenInGame || !M->GetStaticMesh()) continue;
			const AActor* O = M->GetOwner();
			if (O && (O->IsA<APawn>() || O->IsA<ASkeletalMeshActor>())) continue;
			const FBoxSphereBounds& B = M->Bounds;
			if (bDbg && bCut && FMath::Sqrt(B.GetBox().ComputeSquaredDistanceToPoint(L)) < 400.f)
				UE_LOG(LogLastGod, Log, TEXT("CamDebug r9 near: %s %s (%s) %.0f cm, radius %.0f, big %d, covers %.2f, inst %d"), *GetNameSafe(O), *M->GetStaticMesh()->GetName(), *M->GetClass()->GetName(),
					FMath::Sqrt(B.GetBox().ComputeSquaredDistanceToPoint(L)), B.SphereRadius, BigMesh(M) ? 1 : 0, Covers(B.GetBox()), Cast<UInstancedStaticMeshComponent>(M) ? Cast<UInstancedStaticMeshComponent>(M)->GetInstanceCount() : -1);
			if (FVector::Dist(B.Origin, L) > B.SphereRadius + 300.f || BigMesh(M)) continue;
			if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(M))
			{
				if (I->GetInstanceCount() > 20000) continue;
				const FBoxSphereBounds MB = I->GetStaticMesh()->GetBounds();
				for (int32 K = 0; K < I->GetInstanceCount(); ++K)
				{
					FTransform X;
					if (!I->GetInstanceTransform(K, X, true) || X.GetScale3D().GetMin() < 0.01f) continue;
					const FBox Bx = MB.TransformBy(X).GetBox();
					if (FMath::Sqrt(Bx.ComputeSquaredDistanceToPoint(L)) > 300.f || Bx.GetExtent().GetMax() > 450.f || (bEye && Bx.IsInside(Eye))) continue;
					if (Covers(Bx) < 0.10f) continue;
					TMap<int32, FTransform>& Saved = CineInstXf.FindOrAdd(I);
					if (Saved.Contains(K) || Stays(I, K)) continue;
					Saved.Add(K, X);
					PutAway(I, K, Bx);
					FTransform Tiny = X;
					Tiny.SetScale3D(FVector(0.001f));
					I->UpdateInstanceTransform(K, Tiny, true, true, true);
					bR6FixFrame = true;
				}
				continue;
			}
			const FBox Box = B.GetBox();
			// (and any prop the lens is touching: the card's barrel stack 7 cm from the lens projected to nothing, its corners
			// behind the lens, and drew as a barrel under the title)
			const float Near = FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(L));
			if (B.SphereRadius < 450.f && ((Near < 300.f && Covers(Box) > 0.10f) || Near < 40.f) && !(bEye && Box.IsInside(Eye)))
			{
				if (bDbg) UE_LOG(LogLastGod, Log, TEXT("CamDebug r9 cine: hid %s (%s)"), *M->GetStaticMesh()->GetName(), *GetNameSafe(O));
				HideC(M);
			}
		}
	}
	// (the depth of field kept on the eyes after any move)
	if (Subject && POV.PostProcessSettings.bOverride_DepthOfFieldFocalDistance)
	{
		FVector E, Fc;
		float Sc;
		if (LGUE3::EyePoint(Subject, E, Fc, Sc)) POV.PostProcessSettings.DepthOfFieldFocalDistance = FVector::Dist(POV.Location, E);
	}
}

// a cutscene's view kept clear of props: a mesh the lens sits inside (a burned log, briars), a small prop filling
// the middle of the frame within 3.5 m (a barrel under the Chapter II card) and a prop between the lens and the
// subject's eyes, chest or hips (a slab over Arin's "(line)") are hidden for the shot; a big one the lens is
// inside moves the lens toward the subject until it is out
void ULGCameraGuard::ClearCineView(ALGCharacter* Arin, AActor* Subject, FMinimalViewInfo& POV, bool bStands)
{
	UWorld* W = Arin->GetWorld();
	TArray<const AActor*> Ign = { Arin };
	if (Subject) Ign.Add(Subject);
	auto Hideable = [this](const UPrimitiveComponent* C, float MaxR)
	{
		const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C);
		if (!M || M->bHiddenInGame || C->Bounds.SphereRadius > MaxR || HearthStays(C)) return false;
		if (Stays(C)) return false;
		if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(M); I && I->GetInstanceCount() > 6) return false;
		const AActor* O = C->GetOwner();
		return !(O && (O->IsA<APawn>() || O->IsA<ASkeletalMeshActor>()));
	};
	auto Hide = [&](UPrimitiveComponent* C) { PutAway(C, -1, C->Bounds.GetBox()); C->SetHiddenInGame(true); CineHidden.Add(C); bR6FixFrame = true; };
	const FVector Keyed = POV.Location;
	float May = -1.f;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		UPrimitiveComponent* In = LensInside(W, POV.Location, Ign);
		if (!In) break;
		// (a thing seen already that the lens of a running shot comes into: no jump of the lens either)
		if (!bCineCutNow && CineKept.Contains(TPair<TWeakObjectPtr<UPrimitiveComponent>, int32>(In, -1))) break;
		if (Hideable(In, 900.f)) { Hide(In); continue; }
		// too big to hide: step toward the subject (or along the view) until out
		FVector Eye, Fc;
		float Sc;
		const bool bAt = Subject && LGUE3::EyePoint(Subject, Eye, Fc, Sc);
		const FVector To = bAt ? (Eye - POV.Location).GetSafeNormal() : POV.Rotation.Vector();
		// (a little, and never up to the one it looks at: LGCore::SceneLens::ClearMay; three times 3.6 m was a leap)
		if (May < 0.f) May = LGCore::SceneLens::ClearMay(bStands, bAt, bAt ? static_cast<float>(FVector::Dist(Eye, Keyed)) : 0.f);
		for (int32 K = 0; K < 12 && LensInside(W, POV.Location, Ign) == In; ++K) POV.Location += To * 30.f;
		bR6FixFrame = true;
		if (FVector::Dist(POV.Location, Keyed) > May + 1.f) { POV.Location = Keyed; break; }
	}
	// a small prop over the middle of the frame, within 7 m
	{
		TMap<UPrimitiveComponent*, int32> Count;
		UPrimitiveComponent* Centre = nullptr;
		const FRotator R = POV.Rotation;
		for (const FVector2D& O : { FVector2D(0.f, 0.f), FVector2D(0.3f, 0.f), FVector2D(-0.3f, 0.f), FVector2D(0.f, 0.22f), FVector2D(0.f, -0.22f) })
		{
			const FVector Dir = FRotationMatrix(R).TransformVector(FVector(1.f, O.X, O.Y)).GetSafeNormal();
			FHitResult Hit;
			if (WorldBetween(W, POV.Location, POV.Location + Dir * 700.f, 0.f, Ign, &Hit))
				if (UPrimitiveComponent* C = Hit.GetComponent(); C && Hideable(C, 350.f)) { Count.FindOrAdd(C)++; if (O.IsZero()) Centre = C; }
		}
		// (three of the five rays, or the middle one and another: a barrel under the Chapter II card)
		for (const TPair<UPrimitiveComponent*, int32>& P : Count) if (P.Value >= 3 || (P.Value >= 2 && P.Key == Centre)) Hide(P.Key);
	}
	// a prop over the subject
	if (Subject && Subject != nullptr)
	{
		TArray<FVector> Pts;
		FVector Eye, Fc;
		float Sc;
		if (LGUE3::EyePoint(Subject, Eye, Fc, Sc)) Pts.Add(Eye);
		FName HB;
		if (const USkeletalMeshComponent* C = HeadPart(Subject, HB))
			for (const TCHAR* B : { TEXT("spine_03"), TEXT("pelvis") }) if (C->GetBoneIndex(B) != INDEX_NONE) Pts.Add(C->GetBoneLocation(B));
		for (const FVector& P : Pts)
			for (int32 K = 0; K < 3; ++K)
			{
				FHitResult Hit;
				if (!WorldBetween(W, POV.Location, P, 0.f, Ign, &Hit)) break;
				UPrimitiveComponent* C = Hit.GetComponent();
				if (!C || !Hideable(C, 700.f)) break;
				Hide(C);
			}
	}
}

void ULGCameraGuard::RestoreCine()
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& C : CineHidden) if (C.IsValid()) C->SetHiddenInGame(false);
	CineHidden.Reset();
	for (TPair<TWeakObjectPtr<UInstancedStaticMeshComponent>, TMap<int32, FTransform>>& P : CineInstXf)
		if (UInstancedStaticMeshComponent* I = P.Key.Get())
			for (const TPair<int32, FTransform>& X : P.Value) I->UpdateInstanceTransform(X.Key, X.Value, true, true, true);
	CineInstXf.Reset();
}

// (blade spec v2, 10.6): a thrown brand hidden behind Arin for more than 0.15 s moves the lens out, sideways
// first (a swing round him toward the brand's side), and back once it has shown for 0.4 s
void ULGCameraGuard::BrandLens(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV)
{
	const ULGTetherComponent* T = Arin->GetTethers();
	bool bHidden = false;
	float Side = 0.f;
	if (T && (T->IsOut(0) || T->IsOut(1)))
	{
		TArray<LGUE3::FCapsule> Caps;
		LGUE3::BodyCapsules(Arin, Caps);
		for (int32 H = 0; H < 2; ++H)
		{
			if (!T->IsOut(H)) continue;
			const FVector B = T->BrandCentre(H);
			FVector2D S;
			if (!LGUE3::Project(B, POV.Location, POV.Rotation, POV.FOV, Aspect(), S) || FMath::Abs(S.X) > 1.f || FMath::Abs(S.Y) > 1.f) continue;
			if (LGUE3::SegmentBlocked(POV.Location, B, Caps, 10.f))
			{
				bHidden = true;
				FVector2D A;
				Side = LGUE3::Project(Arin->GetActorLocation(), POV.Location, POV.Rotation, POV.FOV, Aspect(), A) && S.X < A.X ? -1.f : 1.f;
			}
		}
	}
	BrandHiddenFor = bHidden ? BrandHiddenFor + Dt : FMath::Max(0.f, BrandHiddenFor - Dt * 0.4f);
	BrandShown = bHidden ? 0.f : BrandShown + Dt;
	if (BrandHiddenFor > 0.15f && bHidden) BrandWant = 28.f * Side;
	else if (BrandShown > 0.4f) BrandWant = 0.f;
	BrandSwing += (BrandWant - BrandSwing) * Damp(0.1f, Dt);
	if (FMath::Abs(BrandSwing) < 0.2f) return;
	// (round his head: the view keeps looking where it looked, turned with the lens)
	FVector H, C;
	float Ht;
	if (!LGUE3::BodyPoints(Arin, H, C, Ht)) return;
	const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(BrandSwing));
	FVector Lens = H + Q.RotateVector(POV.Location - H);
	FCollisionQueryParams QP(SCENE_QUERY_STAT(LGBrandLens), false, Arin);
	FHitResult Hit;
	if (Arin->GetWorld()->SweepSingleByChannel(Hit, H, Lens, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(15.f), QP) && !Hit.bStartPenetrating) Lens = H + (Lens - H) * FMath::Max(0.4f, Hit.Time);
	POV.Location = Lens;
	POV.Rotation.Yaw += BrandSwing;
	bR6FixFrame = true;
}

static TAutoConsoleVariable<int32> CVarHeadgearStays(TEXT("lg.HeadgearStays"), 1, TEXT("1.0.50: in a scene a speaker keeps what he wears on his head (Veyr's helmet, a crown); 0: it is hidden like a weapon that covers his eyes, as 1.0.49"));

// what round 7's traces could not see. The lens inside a mesh that answers no trace (the burned log at the
// Cinderwood's edge: 7.5, 14.5 and 21 s near-black), the briars and their embers at the Tallow scene's cuts, a prop or a
// cart's shaft a metre from the lens filling a third of the frame (the Chapter II card), and the speaker's own gear over
// the face (Mardun's axe and ice in his last speech): each hidden for the shot (a single instance of a many-instance
// mesh is put away at a thousandth of its size and put back on the cut)
void ULGCameraGuard::ClearCineViewR8(ALGCharacter* Arin, AActor* Subject, FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	const FVector L = POV.Location;
	auto Hide = [&](UPrimitiveComponent* C) { if (!C->bHiddenInGame && !Stays(C)) { PutAway(C, -1, C->Bounds.GetBox()); C->SetHiddenInGame(true); CineHidden.Add(C); bR6FixFrame = true; } };
	auto Big = [](const UStaticMeshComponent* M)
	{
		if (HearthStays(M)) return true;
		const UStaticMesh* SM = M->GetStaticMesh();
		const FString N = SM ? SM->GetName().ToLower() : FString();
		for (const TCHAR* K : { TEXT("cabin"), TEXT("hut"), TEXT("house"), TEXT("terrain"), TEXT("landscape"), TEXT("cliff"), TEXT("wall"), TEXT("floor"), TEXT("ground"), TEXT("roof"), TEXT("tent"), TEXT("hill"), TEXT("embankment"), TEXT("sky") })
			if (N.Contains(K)) return true;
		return false;
	};
	FVector Eye = FVector::ZeroVector, Fc;
	float Sc = 1.f;
	const bool bEye = Subject && LGUE3::EyePoint(Subject, Eye, Fc, Sc);
	const float Asp = Aspect();
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* M = *It;
		if (!M || M->GetWorld() != W || !M->IsRegistered() || !M->IsVisible() || M->bHiddenInGame || !M->GetStaticMesh()) continue;
		const AActor* O = M->GetOwner();
		const bool bBody = O && (O->IsA<APawn>() || O->IsA<ASkeletalMeshActor>());
		const FBoxSphereBounds& B = M->Bounds;
		if (FVector::Dist(B.Origin, L) > B.SphereRadius + 400.f) continue;
		// the speaker's own gear (a weapon, ice on the shoulders) over the eyes
		if (bBody)
		{
			// (a foe's own: Mardun's axe and ice; never Arin's gloves and brands or a cast member's head wrap)
			// (lg.HeadgearStays: and never what he wears on his head. Veyr's horned helmet is his face: it went as he began
			// to speak, and an empty hood spoke on)
			const bool bWorn = CVarHeadgearStays.GetValueOnGameThread() != 0 && M->GetAttachSocketName() == TEXT("head");
			if (bEye && !bWorn && O == Subject && O->IsA<ALGEnemy>() && !M->IsA<UInstancedStaticMeshComponent>() && B.SphereRadius < 400.f)
			{
				FVector Hit, Nrm;
				float T;
				const FVector To = Eye + (L - Eye).GetSafeNormal() * 6.f;
				if (FMath::LineExtentBoxIntersection(B.GetBox().ExpandBy(-0.1f * B.BoxExtent.GetMin()), L, To, FVector::ZeroVector, Hit, Nrm, T)) Hide(M);
			}
			continue;
		}
		if (Big(M) || B.SphereRadius > 1200.f) continue;
		if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(M))
		{
			if (I->GetInstanceCount() > 20000) continue;
			const FBoxSphereBounds MB = I->GetStaticMesh()->GetBounds();
			for (int32 K = 0; K < I->GetInstanceCount(); ++K)
			{
				FTransform X;
				if (!I->GetInstanceTransform(K, X, true) || X.GetScale3D().GetMin() < 0.01f) continue;
				const FBox Bx = MB.TransformBy(X).GetBox();
				if (!Bx.ExpandBy(-2.f).IsInside(L)) continue;
				TMap<int32, FTransform>& Saved = CineInstXf.FindOrAdd(I);
				if (Saved.Contains(K) || Stays(I, K)) continue;
				Saved.Add(K, X);
				PutAway(I, K, Bx);
				FTransform Tiny = X;
				Tiny.SetScale3D(FVector(0.001f));
				I->UpdateInstanceTransform(K, Tiny, true, true, true);
				bR6FixFrame = true;
			}
			continue;
		}
		const FBox Box = B.GetBox();
		// the lens inside its box (a log, briars, a barrel), whether or not it answers a trace
		if (Box.ExpandBy(-2.f).IsInside(L)) { Hide(M); continue; }
		// a prop crowding the lens: within 2.5 m of it, covering an eighth of the frame, the subject not inside it
		if (B.SphereRadius < 450.f && FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(L)) < 250.f && !(bEye && Box.IsInside(Eye)))
		{
			FVector2D Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
			int32 Front = 0;
			for (int32 K = 0; K < 8; ++K)
			{
				const FVector P(K & 1 ? Box.Max.X : Box.Min.X, K & 2 ? Box.Max.Y : Box.Min.Y, K & 4 ? Box.Max.Z : Box.Min.Z);
				FVector2D S;
				if (!LGUE3::Project(P, L, POV.Rotation, POV.FOV, Asp, S)) continue;
				++Front;
				Lo = FVector2D(FMath::Min(Lo.X, S.X), FMath::Min(Lo.Y, S.Y));
				Hi = FVector2D(FMath::Max(Hi.X, S.X), FMath::Max(Hi.Y, S.Y));
			}
			if (Front >= 2)
			{
				Lo = FVector2D(FMath::Max(Lo.X, -1.f), FMath::Max(Lo.Y, -1.f));
				Hi = FVector2D(FMath::Min(Hi.X, 1.f), FMath::Min(Hi.Y, 1.f));
				const float Area = FMath::Max(0.f, Hi.X - Lo.X) * FMath::Max(0.f, Hi.Y - Lo.Y) / 4.f;
				if (Area > 0.12f) Hide(M);
			}
		}
	}
	// embers and sparks at the lens (the briars' sparks filled the Tallow cuts' first frames)
	for (TObjectIterator<UNiagaraComponent> It; It; ++It)
	{
		UNiagaraComponent* N = *It;
		if (!N || N->GetWorld() != W || !N->IsRegistered() || !N->IsVisible() || N->bHiddenInGame) continue;
		if (N->Bounds.SphereRadius > 6000.f) continue;
		// (SK-05: a hearth's fire only by its middle: its bounds hold a lens that stands metres off the flame)
		const bool bGroundFire = CVarHearthStays.GetValueOnGameThread() != 0 && N->GetAsset() && N->GetAsset()->GetName() == TEXT("NS_Fire");
		if (LGCore::SceneLens::HidesEffect(N->Bounds.GetBox().ExpandBy(-5.f).IsInside(L), static_cast<float>(FVector::Dist(N->Bounds.Origin, L)), bGroundFire)) Hide(N);
	}
}

void ULGCameraGuard::HideVfx(UWorld* W, ALGCharacter* Arin, const FVector& Lens, const FVector& Head, const FVector& Chest, float Dt)
{
	TArray<FSphere> Sph;
	TArray<UNiagaraComponent*> Comps;
	LiveVfx(W, Arin->GetActorLocation(), 2500.f, Arin, Sph, &Comps);
	// a fight's mist, steam or smoke between
	// the lens and the boss's body goes too, not only one over Arin (his own attached aura stays: it is on him)
	FVector BossAt = FVector::ZeroVector;
	bool bBoss = false;
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
		if (It->IsBoss() && !It->IsHidden() && FVector::Dist(It->GetActorLocation(), Arin->GetActorLocation()) < 4000.f)
		{
			FVector O, X;
			It->GetActorBounds(true, O, X);
			BossAt = O;
			bBoss = true;
			break;
		}
	for (int32 I = 0; I < Comps.Num(); ++I)
	{
		const AActor* O = Comps[I]->GetOwner();
		// (an effect placed in the level, a brazier's fire, stays: only the fights' own)
		if (O && O->IsA<ANiagaraActor>()) continue;
		// (and so does a fire the game lights on the level's own things, a cairn's flame or a yard's fire pit: it went
		// out as the view passed it and came back after)
		if (LGUE3::SolidOn() && O && (O->IsA<ALGCheckpoint>() || O->IsA<AStaticMeshActor>())) continue;
		const TArray<FSphere> One = { Sph[I] };
		const FString Nm = Comps[I]->GetAsset() ? Comps[I]->GetAsset()->GetName() : FString();
		const bool bFog = Nm.Contains(TEXT("Mist")) || Nm.Contains(TEXT("Steam")) || Nm.Contains(TEXT("Smoke"));
		const bool bOverBoss = bBoss && bFog && !Comps[I]->GetAttachParent() && VfxOver(One, Lens, BossAt) != INDEX_NONE;
		if (!bOverBoss && VfxOver(One, Lens, Head) == INDEX_NONE && VfxOver(One, Lens, Chest) == INDEX_NONE) continue;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogLastGod, Log, TEXT("CamGuard hide effect %s of %s%s"), *Nm, *GetNameSafe(O), bOverBoss ? TEXT(" (over the boss)") : TEXT(""));
#endif
		Comps[I]->SetHiddenInGame(true);
		VfxHidden.Add(Comps[I], 0.f);
	}
	for (auto It = VfxHidden.CreateIterator(); It; ++It)
	{
		UNiagaraComponent* N = It.Key().Get();
		if (!N || !N->IsActive()) { if (N) N->SetHiddenInGame(false); It.RemoveCurrent(); continue; }
		const FBoxSphereBounds& Bd = N->Bounds;
		const float Rb = FMath::Min(Bd.SphereRadius, static_cast<float>(Bd.BoxExtent.GetMax()));
		// (a cloud is let go by its grown size, the one LiveVfx hid it by: 0.6 of its fixed bounds let the
		// Fury's smoke back over Arin half a second after hiding it)
		const bool bCloudNow = LGUE3::R11On() && N->GetAsset() && !N->GetAsset()->GetName().Contains(TEXT("Spark")) && !N->GetAsset()->GetName().Contains(TEXT("Kick"));
		const TArray<FSphere> One = { FSphere(Bd.Origin, bCloudNow ? FMath::Max(Rb * 0.6f, CloudRadius(Rb, SystemAge(N))) : Rb * 0.6f) };
		const FString Nm = N->GetAsset() ? N->GetAsset()->GetName() : FString();
		const bool bFogOverBoss = bBoss && !N->GetAttachParent() && (Nm.Contains(TEXT("Mist")) || Nm.Contains(TEXT("Steam")) || Nm.Contains(TEXT("Smoke"))) && VfxOver(One, Lens, BossAt) != INDEX_NONE;
		const bool bOver = bFogOverBoss || VfxOver(One, Lens, Head) != INDEX_NONE || VfxOver(One, Lens, Chest) != INDEX_NONE;
		It.Value() = bOver ? 0.f : It.Value() + Dt;
		if (It.Value() > 0.3f) { N->SetHiddenInGame(false); It.RemoveCurrent(); }
	}
	if (VfxHidden.Num()) bR6FixFrame = true;
}

bool ULGCameraGuard::GiantFraming(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bRespawn)
{
	// in a giant's fight the lens stands on the far side of Arin from the giant, raised, and looks past him at
	// it: Arin in front, the giant beyond him, so its arms, spines and flames come between them only when it stands over
	// him (r5 looked up at it from 10 m on its far side, r6 from 9-11 m level with its chest, round 7's first try from
	// above it: Arin hidden behind its arms in about a quarter of the samples each time)
	UWorld* W = Arin->GetWorld();
	const ALGEnemy* G = nullptr;
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
		if (It->IsBoss() && It->IsGiant() && !It->IsDead() && !It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 2500.f) { G = *It; break; }
	namespace CS = LGCore::CamSteady;
	// (LGCore/LGCamSteady.h 17): no giant left and his pivot jumped, a defeat's respawn took the giant with its wave:
	// the framing is let go whole on this frame (it eased out over half a second, its lens and turn still where he died, and
	// over GiantHoldW it kept the respawn rule from clearing the play state: b31 ch3, three retries, the view 15 to 138
	// degrees off his look and his head out of the frame for up to 0.37 s). The giant spawned again eases in from nothing
	if (CS::GiantLetGo(G != nullptr, bRespawn))
	{
		if (GiantW >= 0.02f)
		{
			++GiantLetGos;
			UE_LOG(LogLastGod, Log, TEXT("CameraGuard camera5: a giant's framing let go at a respawn (weight %.2f, its lens %.0f cm from him; %d so far)"), GiantW, FVector::Dist(GiantLens, Arin->GetActorLocation()), GiantLetGos);
		}
		GiantW = 0.f;
		bGiantInit = GiantInitRot = bGiantViewInit = false;
		GiantYaw = GiantYawNext = GiantSearchCool = 0.f;
		return false;
	}
	GiantW = CS::GiantWeight(GiantW, G != nullptr, Dt);
	if (GiantW < 0.02f || (!G && !bGiantInit)) { bGiantInit = bGiantViewInit = false; return false; }
	FVector ViewLens = bGiantViewInit ? GiantView : GiantLens;
	if (G)
	{
		FVector H, C, BH, BC;
		float Ht, BHt;
		LGUE3::BodyPoints(Arin, H, C, Ht);
		LGUE3::BodyPoints(G, BH, BC, BHt);
		FVector Dir = (Arin->GetActorLocation() - G->GetActorLocation()) * FVector(1.f, 1.f, 0.f);
		if (Dir.SizeSquared() < 2500.f) Dir = -POV.Rotation.Vector() * FVector(1.f, 1.f, 0.f);
		Dir = Dir.GetSafeNormal();
		// (the side: the one the lens is already on, so it does not swing across when he passes under the giant)
		FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
		if (bGiantInit && FVector::DotProduct(GiantLens - Arin->GetActorLocation(), Side) < 0.f) Side = -Side;
		const float R = G->GetBodyRadius() * 100.f;
		const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
		const FVector Feet = Arin->GetActorLocation() - FVector(0.f, 0.f, Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f);
		FVector Want = Feet + Dir * (430.f + 0.35f * R) + Side * 110.f + FVector(0.f, 0.f, 290.f);
		// r7's lens 4.3 m back and 2.9 m up left Arin 70-100 px tall with Mardun's head above the frame: search the
		// lens's distance, height and aim for Arin at least 150 px tall, the giant's head inside the frame, his feet in it
		// and Arin seen past the giant's arms
		// (Mardun only: the Thornwarden's round 7 framing read well, its fight needed only smaller bursts, ULGFXSubsystem)
		// round 10: both giants searched (the Thornwarden's head was above the frame almost all fight, and the lens pressed
		// into its belly at 134 s with Arin unseen): further back and lower options, the aim up to its head, a lens inside
		// or against the giant's body capsules ruled out, and the giant's head in frame worth more
		const bool bR10 = LGUE3::R10On();
		const bool bR8 = LGUE3::R8On() && (G->GetKind() == ELGFoeKind::Mardun || bR10);
		TArray<LGUE3::FCapsule> GCaps;
		if (bR10) LGUE3::BodyCapsules(G, GCaps, false, 1.35f);
		// (how far a point stands outside the giant's body: under 0 inside a capsule)
		auto Room = [&GCaps](const FVector& P, FVector* Away = nullptr)
		{
			float Best = 1e9f;
			for (const LGUE3::FCapsule& K : GCaps)
			{
				const FVector Q = FMath::ClosestPointOnSegment(P, K.A, K.B);
				const float D = static_cast<float>(FVector::Dist(P, Q)) - K.R;
				if (D < Best) { Best = D; if (Away) *Away = (P - Q).GetSafeNormal(); }
			}
			return Best;
		};
		if (bR8 && (GiantSearchCool -= Dt) <= 0.f)
		{
			GiantSearchCool = 0.25f;
			if (!bR10) LGUE3::BodyCapsules(G, GCaps, false, 1.35f);
			const float Asp = Aspect();
			static const TArray<float> Backs8 = { 270.f, 330.f, 400.f, 480.f }, Backs10 = { 330.f, 400.f, 480.f, 570.f, 660.f };
			static const TArray<float> Ups8 = { 130.f, 180.f, 240.f }, Ups10 = { 110.f, 150.f, 200.f, 250.f };
			static const TArray<float> Aims8 = { 0.25f, 0.45f, 0.65f }, Aims10 = { 0.35f, 0.55f, 0.75f, 0.9f };
			// and turned round Arin (25 and 45 degrees each way), scored with the live bursts over him: with the
			// side fixed, no option stepped out from behind an arm, the tail or a burst on the giant -> Arin line
			const bool bR11 = LGUE3::R11On();
			TArray<FSphere> Vfx;
			if (bR11) LiveVfx(W, Arin->GetActorLocation(), 1500.f, Arin, Vfx);
			static const TArray<float> Yaws0 = { 0.f }, Yaws11 = { 0.f, 25.f, -25.f, 45.f, -45.f };
			float SeenNow = 1.f;
			if (bR11 && bGiantInit && GiantInitRot) SeenNow = LGUE3::ArinSeen(W, Arin, GiantLens, GiantRot, POV.FOV, Asp, GCaps, 0.98f, 0.98f, true, &Vfx).Frac();
			FMarks Marks;
			ArinMarks(Arin, true, Marks);
			// the pick is the one it always was; only a lens that could not win even with all of him seen is left
			// without its lines through the world
			struct FPick { float Back, Up, AimK, Yaw; int32 Lines; };
			auto Search = [&](bool bAll)
			{
				FPick Pick{ GiantBack, GiantUp, GiantAimK, GiantYawNext, 0 };
				float Best = -1e9f;
				for (const float Yaw : bR11 ? Yaws11 : Yaws0)
				{
					const FVector DirY = Dir.RotateAngleAxis(Yaw, FVector::UpVector), SideY = Side.RotateAngleAxis(Yaw, FVector::UpVector);
					for (const float Back : bR10 ? Backs10 : Backs8)
						for (const float Up : bR10 ? Ups10 : Ups8)
							for (const float AimK : bR10 ? Aims10 : Aims8)
							{
								if (Yaw != 0.f && (AimK < 0.5f || AimK > 0.8f)) continue;
								const FVector Lens = Feet + DirY * (Back + 0.25f * R) + SideY * 100.f + FVector(0.f, 0.f, Up);
								const FVector AimP = FMath::Lerp(C, BH, AimK);
								const FRotator Rt = (AimP - Lens).Rotation();
								FVector2D Sh, Sf, Sg, Sc;
								const bool bH = LGUE3::Project(H + FVector(0.f, 0.f, 12.f), Lens, Rt, POV.FOV, Asp, Sh);
								const bool bF = LGUE3::Project(Feet, Lens, Rt, POV.FOV, Asp, Sf);
								const bool bG = LGUE3::Project(BH + FVector(0.f, 0.f, 25.f), Lens, Rt, POV.FOV, Asp, Sg);
								if (!bH || !bF) continue;
								const float Px = (Sh.Y - Sf.Y) * 360.f;
								const bool bFeetIn = Sf.Y > -0.86f && FMath::Abs(Sf.X) < 0.9f;
								const bool bHeadIn = bG && Sg.Y < 0.86f && Sg.Y > -0.9f && FMath::Abs(Sg.X) < 0.95f;
								const bool bChestIn = bR10 && LGUE3::Project(BC, Lens, Rt, POV.FOV, Asp, Sc) && Sc.Y < 0.9f && FMath::Abs(Sc.X) < 0.95f;
								float Near = 0.f, Over = 0.f;
								// (its steps from the best lens so far, as ever: the lists' order counts)
								auto Score = [&](float Seen)
								{
									float S = FMath::Min(Px, 260.f) + (Px >= 150.f ? 80.f : 0.f) + (bHeadIn ? 120.f : 0.f) + (bFeetIn ? 60.f : 0.f) + 260.f * Seen - 0.15f * FMath::Abs(Back - Pick.Back) - 0.2f * FMath::Abs(Up - Pick.Up);
									// (its head and the top of its body in frame, not cut at the frame's top edge; Arin at least 120 px)
									if (bR10) S += (bHeadIn ? 120.f : -60.f) + (bChestIn ? 40.f : 0.f) + (Px >= 120.f ? 0.f : -150.f);
									S -= Near;
									S -= Over;
									// (a turn costs, so the lens does not swing round for nothing)
									if (bR11) S -= 1.2f * FMath::Abs(Yaw - GiantYaw) + 0.6f * FMath::Abs(Yaw);
									return S;
								};
								if (!bAll && Score(1.f) <= Best) continue;
								if (bR10)
								{
									const float Space = Room(Lens);
									if (Space < 60.f) Near = 400.f + 4.f * (60.f - Space);
									// (and nothing of the giant between the lens and Arin's head)
									for (int32 K = 1; K < 4; ++K) if (Room(FMath::Lerp(Lens, H, K / 4.f)) < 0.f) { Over = 120.f; break; }
								}
								const float Seen = SeenIfBetter(W, Arin, Marks, Lens, Rt, POV.FOV, Asp, GCaps, bR11 ? &Vfx : nullptr, Best, Score, bAll, Pick.Lines);
								if (Seen < 0.f) continue;
								const float S = Score(Seen);
								if (S > Best) { Best = S; Pick.Back = Back; Pick.Up = Up; Pick.AimK = AimK; Pick.Yaw = Yaw; }
							}
				}
				return Pick;
			};
			const FPick Pick = Search(false);
#if !UE_BUILD_SHIPPING
			// (-devGiantCheck: the search as it was beside it, whether the two agree and what each takes)
			static const bool bCheck = FParse::Param(LGLaunch::Line(), TEXT("devGiantCheck"));
			if (bCheck)
			{
				static int32 Num = 0, Other = 0, Lines = 0, LinesAll = 0;
				static double Ms = 0.0, MsAll = 0.0;
				const double T0 = FPlatformTime::Seconds();
				Search(false);
				const double T1 = FPlatformTime::Seconds();
				const FPick All = Search(true);
				Ms += (T1 - T0) * 1000.0;
				MsAll += (FPlatformTime::Seconds() - T1) * 1000.0;
				Lines += Pick.Lines;
				LinesAll += All.Lines;
				const bool bOther = All.Back != Pick.Back || All.Up != Pick.Up || All.AimK != Pick.AimK || All.Yaw != Pick.Yaw;
				if (bOther) ++Other;
				if (++Num % 40 == 0 || bOther) UE_LOG(LogLastGod, Log, TEXT("CamGuard giant search: %d so far, %d with another pick than every lens traced gives; %.0f lines a search against %.0f, %.2f ms against %.2f"), Num, Other, float(Lines) / Num, float(LinesAll) / Num, Ms / Num, MsAll / Num);
			}
#endif
			GiantBack = Pick.Back;
			GiantUp = Pick.Up;
			GiantAimK = Pick.AimK;
			GiantYawNext = Pick.Yaw;
			if (bR11) { GiantYaw = GiantYawNext; if (SeenNow < 0.7f) GiantSearchCool = 0.1f; }
		}
		if (LGUE3::R11On()) { Dir = Dir.RotateAngleAxis(GiantYaw, FVector::UpVector); Side = Side.RotateAngleAxis(GiantYaw, FVector::UpVector); }
		if (bR8) Want = Feet + Dir * (GiantBack + 0.25f * R) + Side * 100.f + FVector(0.f, 0.f, GiantUp);
		// (walls and pillars: the lens stops in front of them, swept out from his chest)
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGGiantFrame), false, Arin);
		Q.AddIgnoredActor(G);
		if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
		FHitResult Hit;
		if (W->SweepSingleByChannel(Hit, C, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Q) && !Hit.bStartPenetrating)
			Want = C + (Want - C) * FMath::Max(0.25f, Hit.Time - 0.03f);
		if (!bGiantInit) { GiantLens = Want; bGiantInit = true; }
		else GiantLens += (Want - GiantLens) * Damp(0.3f, Dt);
		// (the eased lens never inside or within 1.5 m of the giant: when it walks into it, out at once along the nearest way out)
		if (bR10)
		{
			FVector Away;
			const float Space = Room(GiantLens, &Away);
			if (Space < 150.f && !Away.IsNearlyZero()) { GiantLens += Away * (150.f - Space); if (++R10GiantPushes % 30 == 1) UE_LOG(LogLastGod, Log, TEXT("Camera r10: giant lens pushed out of %s (%d frames so far, %.0f cm in)"), *G->GetName(), R10GiantPushes, 150.f - Space); }
		}
		// the pushed-out lens stops in front of walls too (the r10 push-out above came after the sweep from his chest)
		// (swept first and eased after, so a wall or a column crossing the chest-to-lens line pulls the view in
		// over a few frames, not in one; the eased lens is kept for the hand-back below)
		FVector Safe = GiantLens;
		if (W->SweepSingleByChannel(Hit, C, Safe, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Q) && !Hit.bStartPenetrating)
			Safe = C + (Safe - C) * FMath::Max(0.25f, Hit.Time - 0.03f);
		if (!bGiantViewInit) { GiantView = Safe; bGiantViewInit = true; }
		else GiantView += (Safe - GiantView) * Damp(0.1f, Dt);
		// (only an eased lens that is itself behind a wall is pulled in at once)
		ViewLens = GiantView;
		if (W->SweepSingleByChannel(Hit, C, ViewLens, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Q) && !Hit.bStartPenetrating)
			ViewLens = C + (ViewLens - C) * FMath::Max(0.25f, Hit.Time - 0.03f);
		GiantView = ViewLens;
		// (the aim a little under the line to the giant's chest: Arin's feet clear the frame's bottom edge and the HUD)
		const FVector Aim = bR8 ? FMath::Lerp(C, BH, GiantAimK) : FMath::Lerp(C, BC, 0.25f) - FVector(0.f, 0.f, 45.f);
		const FVector Look = Aim - ViewLens;
		FRotator Rt = Look.Rotation();
		// (phone 168, LGCore/LGCamSteady.h 18): his whole body, crest to knees, inside the frame from where the lens
		// stands (and Arin's feet with him when both fit; the head wins when they cannot)
		if (bR10)
		{
			const FBox GB = LGUE3::BodyBox(G);
			const float Top = GB.IsValid ? static_cast<float>(GB.Max.Z) : static_cast<float>(BH.Z) + 25.f;
			const float FeetZ = GB.IsValid ? static_cast<float>(GB.Min.Z) : G->GetFeetZ();
			const FVector At = G->GetActorLocation();
			const float HeadDeg = static_cast<float>((FVector(At.X, At.Y, Top) - ViewLens).Rotation().Pitch);
			const float KneeDeg = FMath::Min(static_cast<float>((FVector(At.X, At.Y, FeetZ + CS::GiantKneeShare * (Top - FeetZ)) - ViewLens).Rotation().Pitch), static_cast<float>((Feet - ViewLens).Rotation().Pitch));
			Rt.Pitch = CS::GiantFitPitch(static_cast<float>(FRotator::NormalizeAxis(Rt.Pitch)), HeadDeg, KneeDeg, CS::HalfVDeg(POV.FOV, Aspect()), CS::GiantEdgeDeg);
		}
		if (!GiantInitRot) { GiantRot = Rt; GiantInitRot = true; }
		else GiantRot = FMath::RInterpTo(GiantRot, Rt, Dt, 5.f);
	}
	else if (bGiantViewInit)
	{
		// the hand-back (no giant, its weight easing out): the last swept lens, still kept out of walls from his chest
		// (it fell back to the unswept GiantLens, which could stand behind a wall while the weight was near 1)
		FVector H, C;
		float Ht;
		if (LGUE3::BodyPoints(Arin, H, C, Ht))
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGGiantFrame), false, Arin);
			if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
			FHitResult Hit;
			if (W->SweepSingleByChannel(Hit, C, GiantView, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Q) && !Hit.bStartPenetrating)
				GiantView = C + (GiantView - C) * FMath::Max(0.25f, Hit.Time - 0.03f);
		}
		ViewLens = GiantView;
	}
	POV.Location = FMath::Lerp(POV.Location, ViewLens, GiantW);
	POV.Rotation = FQuat::Slerp(POV.Rotation.Quaternion(), GiantRot.Quaternion(), GiantW).Rotator();
	POV.Rotation.Roll = 0.f;
	bR6FixFrame = true;
	if (!G && GiantW < 0.05f) { bGiantInit = false; GiantInitRot = false; bGiantViewInit = false; }
	return GiantW > CS::GiantHoldW;
}

void ULGCameraGuard::HideProps(UWorld* W, ALGCharacter* Arin, const FVector& Lens, const FVector& Head, const FVector& Chest, float Dt)
{
	// (Arin hidden for over 0.8 s with the guard's search finding no open side: any rock or mound up to 14 m across)
	CoveredFor = (bActive && Clear <= 0.f) ? CoveredFor + Dt : 0.f;
	const bool bStuck = CoveredFor > 0.8f;
	auto Fadeable = [bStuck](const UPrimitiveComponent* C)
	{
		if (!C || !C->IsA<UStaticMeshComponent>()) return false;
		if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C); I && I->GetInstanceCount() > 6) return false;
		// (scenery the props channel made solid for the guard only: it blocks nothing in play)
		const bool bProp = C->GetCollisionResponseToChannel(LGUE3::PropsChannel) == ECR_Block && C->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore
			&& C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore && C->Bounds.SphereRadius < 1200.f;
		// (a snow mound he walks through, collision-less; never a wall or a column, which block bodies)
		return bProp || (bStuck && C->Bounds.SphereRadius < 700.f && C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block);
	};
	// (nothing solid is hidden: SolidLens goes round it. What was hidden before the switch comes back below)
	const bool bHides = !LGUE3::SolidOn();
	for (const FVector& P : { Chest, Head })
		for (int32 K = 0; K < 3 && bHides; ++K)
		{
			FHitResult Hit;
			if (!WorldBetween(W, Lens, P, 0.f, { Arin }, &Hit)) break;
			UPrimitiveComponent* C = Hit.GetComponent();
			if (!Fadeable(C)) break;
			if (!PropHidden.Contains(C) && (PropCover.FindOrAdd(C, 0.f) += Dt) < LGCore::CamSteady::SeeCoverLookS) break;
#if !UE_BUILD_SHIPPING
			if (!PropHidden.Contains(C)) UE_LOG(LogLastGod, Log, TEXT("CamGuard hide props %s/%s"), *GetNameSafe(C->GetOwner()), *GetNameSafe(C));
#endif
			C->SetHiddenInGame(true);
			PropHidden.Add(C, 0.f);
		}
	// (a cover that has not lasted is forgotten once the line is clear of it; the clock is per crossing)
	for (auto It = PropCover.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* C = It.Key().Get();
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPropCover), true);
		if (!C || PropHidden.Contains(C) || !(C->LineTraceComponent(H, Lens, Chest, Q) || C->LineTraceComponent(H, Lens, Head, Q))) It.RemoveCurrent();
	}
	for (auto It = PropHidden.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* C = It.Key().Get();
		if (!C) { It.RemoveCurrent(); continue; }
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPropFade), true);
		const bool bOver = C->LineTraceComponent(H, Lens, Chest, Q) || C->LineTraceComponent(H, Lens, Head, Q) || C->LineTraceComponent(H, Chest, Lens, Q);
		It.Value() = bOver ? 0.f : It.Value() + Dt;
		if (It.Value() > 0.4f) { if (!SeeHidden.Contains(C)) C->SetHiddenInGame(false); It.RemoveCurrent(); }
	}
	if (PropHidden.Num()) bR6FixFrame = true;
}

void ULGCameraGuard::FadeNearLens(UWorld* W, ALGCharacter* Arin, const FMinimalViewInfo& POV, float Dt)
{
	// (a thin prop within NearLineCm of the lens's line to his chest or head, short of him,
	// is hidden; never one beside, past him or behind the lens: a pillar is real and stops the arm. Round 28, the soak: every
	// third frame)
	if (++NearFrame % 3 != 0) return;
	// (a thing near the lens is an obstacle too: SolidLens moves the lens off it, it is never hidden)
	if (LGUE3::SolidOn() && NearHidden.Num() == 0) return;
	const bool bHides = !LGUE3::SolidOn();
	const FVector L = POV.Location;
	FVector Head, Chest; float Ht = 180.f;
	if (!LGUE3::BodyPoints(Arin, Head, Chest, Ht)) return;
	namespace CS = LGCore::CamSteady;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGNearLens), false, Arin);
	const FCollisionShape Ball = FCollisionShape::MakeSphere(CS::NearLineCm);
	TSet<UPrimitiveComponent*> OnLine;
	for (const FVector& P : { Chest, Head })
	{
		const float Len = FVector::Dist(L, P);
		TArray<FHitResult> Hits;
		if (bHides) W->SweepMultiByObjectType(Hits, L, P, FQuat::Identity, Obj, Ball, Q);
		for (const FHitResult& H : Hits)
		{
			if (H.bStartPenetrating) continue; // at or behind the lens
			if (H.Distance > Len - CS::NearBeforeHimCm) continue; // at or past him
			UPrimitiveComponent* C = H.GetComponent();
			if (!C || !C->IsA<UStaticMeshComponent>()) continue;
			if (LGUE3::SeeOn() && !LGUE3::SeeThrough(C)) continue;
			if (!LGCore::IsNearLensOccluder(C->Bounds.BoxExtent.X, C->Bounds.BoxExtent.Y, C->Bounds.BoxExtent.Z, C->Bounds.SphereRadius, H.ImpactNormal.Z)) continue;
			if (const AActor* Ow = C->GetOwner(); Ow && (Ow->IsA<ALGEnemy>() || Ow->IsA<ALGCharacter>())) continue;
			if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C); I && I->GetInstanceCount() > 6) continue;
			if (float* Held = NearHidden.Find(C)) { *Held = 0.f; continue; }
			if (PropHidden.Contains(C) || OnLine.Contains(C)) continue;
			OnLine.Add(C);
			// (orbit, the tulsi's fern at 81-90 cm blinked on both turns: a prop swung past stays drawn; only one the
			// line has stayed on for SeeCoverLookS goes, the thumb's turn as EYE's, as the other cover rules)
			if ((NearCover.FindOrAdd(C, 0.f) += Dt * 3.f) < CS::SeeCoverLookS) continue;
			NearCover.Remove(C);
			C->SetHiddenInGame(true); ++NearFades;
#if !UE_BUILD_SHIPPING
			UE_LOG(LogLastGod, Log, TEXT("CamGuard hide near %s/%s %.0f cm"), *GetNameSafe(C->GetOwner()), *GetNameSafe(C), H.Distance);
#endif
			NearHidden.FindOrAdd(C) = 0.f;
		}
	}
	// (a cover that has not lasted is forgotten once the line is clear of it; the clock is per crossing)
	for (auto It = NearCover.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !OnLine.Contains(It.Key().Get())) It.RemoveCurrent();
	// back once it has been off both lines (the same ball, 10 cm wider) for SeeShowS
	const FCollisionShape Wide = FCollisionShape::MakeSphere(CS::NearLineCm + 10.f);
	for (auto It = NearHidden.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* C = It.Key().Get();
		if (!C) { It.RemoveCurrent(); continue; }
		FHitResult H;
		const bool bOver = C->SweepComponent(H, L, Chest, FQuat::Identity, Wide) || C->SweepComponent(H, L, Head, FQuat::Identity, Wide);
		It.Value() = bOver ? 0.f : It.Value() + Dt * 3.f;
		if (It.Value() > CS::SeeShowS) { if (!PropHidden.Contains(C) && !SeeHidden.Contains(C)) C->SetHiddenInGame(false); It.RemoveCurrent(); }
	}
}

void ULGCameraGuard::RestoreVfx()
{
	RestoreSee();
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, float>& P : NearHidden) if (P.Key.IsValid()) P.Key->SetHiddenInGame(false);
	NearHidden.Reset();
	NearCover.Reset();
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, float>& P : PropHidden) if (P.Key.IsValid()) P.Key->SetHiddenInGame(false);
	PropHidden.Reset();
	PropCover.Reset();
	for (const TPair<TWeakObjectPtr<UNiagaraComponent>, float>& P : VfxHidden) if (P.Key.IsValid()) P.Key->SetHiddenInGame(false);
	VfxHidden.Reset();
}

bool ULGCameraGuard::FaceView(ALGCharacter* Arin, AActor* Subject, const FMinimalViewInfo& Keyed, bool bSearch, FVector& OutLens, FRotator& OutRot)
{
	UWorld* W = Arin ? Arin->GetWorld() : nullptr;
	FVector Eye, Face, H, C;
	float Scale = 1.f, Ht = 180.f;
	if (!W || !LGUE3::EyePoint(Subject, Eye, Face, Scale) || !LGUE3::BodyPoints(Subject, H, C, Ht)) return false;
	const bool bGiant = Ht > 400.f;
	// (the father dying in the snow seen from above for 12 s, his body across the frame like a frame
	// turned on its side): a face turned to the sky is not orbited (only a lens above it would see it); the keyed shot,
	// low beside the two of them, stands
	if (Face.Z > 0.6f) { bFaceView = false; return false; }
	// (and a boss standing in a scene, the keyed shot over Arin's shoulder, the two of them in it, stands: an orbit
	// found no face under a cloak and a cage)
	if (Subject->FindComponentByClass<ULGBossLook>()) { bFaceView = false; return false; }
	// the face's way across the ground (a face to the sky, a body lying down: the keyed lens's side)
	FVector Fh(Face.X, Face.Y, 0.f);
	if (Fh.SizeSquared() < 0.05f) Fh = FVector(Keyed.Location.X - Eye.X, Keyed.Location.Y - Eye.Y, 0.f);
	Fh = Fh.GetSafeNormal();
	const float Asp = Aspect();
	const float VTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Keyed.FOV, 5.f, 170.f)) * 0.5f) / FMath::Max(0.1f, Asp);
	// a medium close-up: about 1.1 m of a man in the frame's height (a giant, 70% of his height)
	// (a close-up, 75 cm of a man: the face measured by its visible part needs it where the floor or ice takes
	// some of it)
	const bool bR8 = LGUE3::R8On();
	const float Want = FMath::Clamp((bGiant ? Ht * 0.7f : (bR8 ? 75.f : 110.f) * Scale) * 0.5f / FMath::Max(0.05f, VTan), bGiant ? Ht * 0.8f : (bR8 ? 120.f : 170.f), bGiant ? Ht * 3.f : 520.f);
	const float MinD = bGiant ? Ht * 0.5f : 120.f;
	TArray<const AActor*> Others;
	if (Subject != Arin) Others.Add(Arin);
	if (const ALGGameMode* M = W->GetAuthGameMode<ALGGameMode>(); M && M->GetDirector())
		for (const TWeakObjectPtr<AActor>& P : M->GetDirector()->GetCutActors()) if (P.IsValid() && P.Get() != Subject) Others.Add(P.Get());
	bool bThrough = false;
	auto Make = [&](float Yaw, float Pitch, float Dist, FVector& Lens, FRotator& Rot)
	{
		const FVector Dir = FRotator(Pitch, Fh.Rotation().Yaw + Yaw, 0.f).Vector();
		float Dd = Dist;
		FHitResult Hit;
		// (when every side is shut, Tallow inside the thorn cage, the lens goes through and the shot hides what
		// stands between, ClearCineView / ClearCineViewR8)
		if (!bThrough && WorldBetween(W, Eye + Dir * 15.f, Eye + Dir * Dist, 12.f, { Subject, Arin }, &Hit)) Dd = FMath::Max(0.f, Hit.Time * (Dist - 15.f) + 15.f - 25.f);
		Lens = Eye + Dir * Dd;
		// the eyes a little above the middle of the frame, the body below them
		// (a close-up aims at the head itself, so the crown stays inside the letterbox)
		const FVector Aim = bGiant ? FMath::Lerp(C, Eye, 0.5f) : bR8 ? Eye + FVector(0.f, 0.f, 2.f * Scale) - Face * 4.f * Scale : FMath::Lerp(C, Eye, 0.7f);
		Rot = (Aim - Lens).Rotation();
		Rot.Roll = 0.f;
		return Dd;
	};
	if (bSearch || !bFaceView || FaceFor.Get() != Subject)
	{
		float Best = -1e9f;
		// (the father dying in the snow seen from straight above, "a frame turned on its side",
		// 12 s: no orbit over 35 degrees; a face to the sky is seen from its side, low)
		TArray<float> Pitches = { 8.f, 20.f, -3.f, -15.f, 35.f };
		// (and from below, for a bowed head: Arin kneeling over his father, his face to the floor, was seen from
		// above his crown for his whole "(line)")
		const bool bR9 = LGUE3::R9On();
		if (bR9) Pitches.Append({ -30.f, -45.f });
		// (Arin's own shoulders and fur kept out of a shot of someone else: Father's lines were seen past a metre
		// of Arin's fur cape filling the left half of the frame)
		TArray<FVector> ArinPts;
		if (bR9 && Subject != Arin)
			if (const USkeletalMeshComponent* AM = Arin->GetMesh())
				for (const TCHAR* Bn : { TEXT("head"), TEXT("neck_01"), TEXT("spine_03"), TEXT("spine_01"), TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("pelvis") })
					if (AM->GetBoneIndex(Bn) != INDEX_NONE) ArinPts.Add(AM->GetBoneLocation(Bn));
		// and his forearms with what they carry, the wrap, the coil (15 cm across), the fist and the brand: the
		// lowerarm bone sits at the elbow, so the wrist half and its gear were in no test, and Arin's raised forearm crossed
		// Father's face for most of his dying lines (Chapter I, 70-77.5 s)
		TArray<LGUE3::FCapsule> ArinGear;
		if (LGUE3::R11On() && Subject != Arin)
			if (const USkeletalMeshComponent* AM = Arin->GetMesh())
			{
				for (const TCHAR* Sd : { TEXT("l"), TEXT("r") })
				{
					const FName Lo(*FString::Printf(TEXT("lowerarm_%s"), Sd)), Hd(*FString::Printf(TEXT("hand_%s"), Sd));
					if (AM->GetBoneIndex(Lo) == INDEX_NONE || AM->GetBoneIndex(Hd) == INDEX_NONE) continue;
					const FVector El = AM->GetBoneLocation(Lo), Wr = AM->GetBoneLocation(Hd);
					ArinPts.Add(Wr);
					ArinPts.Add((El + Wr) * 0.5f);
					ArinGear.Add({ El, Wr + (Wr - El).GetSafeNormal() * 8.f, 9.f });
				}
				if (const ULGTetherComponent* T = Arin->FindComponentByClass<ULGTetherComponent>())
					for (int32 Hb = 0; Hb < 2; ++Hb)
					{
						const FTransform Bt = T->BrandTransform(Hb);
						if (!Bt.Equals(FTransform::Identity)) ArinGear.Add({ Bt.GetLocation(), T->BrandTip(Hb), 6.f });
					}
			}
		// what hides a face only takes points away, so a lens that could not beat the best one so far with nothing in
		// its way is not traced. The same lens wins, from a few looks
		LGUE3::FFaceBodies Bodies;
		LGUE3::FaceBodies(Subject, Others, Bodies);
		for (float Pitch : Pitches)
			for (float Yaw : { 0.f, 25.f, -25.f, 45.f, -45.f, 65.f, -65.f })
			{
				const float Turned = 0.35f * FMath::Abs(Yaw) + 0.45f * FMath::Abs(Pitch - 8.f);
				if (440.f + (bR8 ? 104.f : 0.f) - Turned < Best - 0.01f) continue;
				FVector Lens;
				FRotator Rot;
				const float Dd = Make(Yaw, Pitch, Want, Lens, Rot);
				if (Dd < MinD) continue;
				FMinimalViewInfo V = Keyed;
				V.Location = Lens;
				V.Rotation = Rot;
				auto Score = [&](const LGUE3::FFaceSeen& F)
				{
					float S = (F.bIn ? 60.f : 0.f) + (F.bToward ? 90.f : 0.f) + (F.bWorldClear ? 100.f : 0.f) + (F.bBodiesClear ? 80.f : 0.f) + (F.bArmClear ? 80.f : 0.f) + (F.bBig ? 30.f : 0.f)
						- 0.35f * FMath::Abs(Yaw) - 0.45f * FMath::Abs(Pitch - 8.f) - 0.12f * FMath::Abs(Dd - Want) - 0.01f * FVector::Dist(Lens, Keyed.Location)
						+ (bR8 ? 0.4f * FMath::Min(F.FacePx, 160.f) + (F.bTopIn ? 40.f : 0.f) : 0.f);
					for (const FVector& P : ArinPts)
						if (FVector::Dist(P, Lens) < 65.f || FMath::PointDistToSegment(P, Lens, Lens + (Eye - Lens) * 0.6f) < 30.f) { S -= 200.f; break; }
					if (ArinGear.Num() && LGUE3::SegmentBlocked(Lens, Eye, ArinGear, 4.f)) S -= 200.f;
					return S;
				};
				if (Score(LGUE3::FaceSeen(W, Subject, V, Asp, Others, 0.92f, 0.70f, &Bodies, false)) <= Best) continue;
				const float S = Score(LGUE3::FaceSeen(W, Subject, V, Asp, Others, 0.92f, 0.70f, &Bodies));
				if (S > Best) { Best = S; FaceYaw = Yaw; FacePitch = Pitch; FaceDist = Want; }
			}
		if (Best < -1e8f && bR8)
		{
			bThrough = true;
			FVector Lens;
			FRotator Rot;
			Make(0.f, 20.f, Want, Lens, Rot);
			Best = 0.f;
			FaceYaw = 0.f; FacePitch = 20.f; FaceDist = Want;
		}
		if (Best < -1e8f) return false;
		bFaceView = true;
		bFaceThrough = bThrough;
		FaceFor = Subject;
	}
	bThrough = bR8 && bFaceThrough;
	Make(FaceYaw, FacePitch, FaceDist, OutLens, OutRot);
	return true;
}

void ULGCameraGuard::SolidifyProps(UWorld* W, bool bAgain)
{
	// scenery with no collision (snow slabs and drifts, planks, hut props) answers the props channel, so the
	// guard and the QA see it (r5: a snow slab between the lens and Arin for 4 s of the Drowned fight, unseen by both);
	// the arm and every gameplay trace still pass through it (on the camera channel the arm pressed the lens against
	// snow drifts round Arin). Opaque meshes 0.7-30 m across only; never cards, planes, water, sky or anything translucent
	// (one prop's rules are LGSolid::SolidifyProp, which the arenas and the play area's barrier props go through
	// too when they spawn after this pass)
	bPropsSolid = true;
	int32 Count = 0, Bodies = 0;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !LGSolid::SolidifyProp(C)) continue;
		++Count;
		Bodies += C->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics ? 1 : 0;
	}
	UE_LOG(LogLastGod, Log, TEXT("CameraGuard r6: %d props without collision answer the props channel, %d of them solid scenery that stops bodies%s"), Count, Bodies, bAgain ? TEXT(" (again, after a scene)") : TEXT(""));
	// (LGCore/LGCamSteady.h 14): and which of the level's meshes are small things the camera passes
	TagSeeThrough(W);
	// (once: the pillars are boxes of their own)
	if (bAgain) return;
	AddArchPillars(W);
#if !UE_BUILD_SHIPPING
	// QA (-devPropsLog): the collision-less meshes left out, by size and kind
	if (FParse::Param(LGLaunch::Line(), TEXT("devPropsLog")))
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			if (It->GetWorld() == W && It->IsRegistered() && It->IsVisible() && It->GetCollisionEnabled() == ECollisionEnabled::NoCollision && It->GetStaticMesh())
				UE_LOG(LogLastGod, Log, TEXT("CameraGuard props-left %s %s r %.0f at %s%s"), *It->GetStaticMesh()->GetName(), *It->GetClass()->GetName(), It->Bounds.SphereRadius, *It->Bounds.Origin.ToCompactString(), It->IsA<UInstancedStaticMeshComponent>() ? *FString::Printf(TEXT(" (%d instances)"), Cast<UInstancedStaticMeshComponent>(*It)->GetInstanceCount()) : TEXT(""));
#endif
}

void ULGCameraGuard::AddArchPillars(UWorld* W)
{
	// (players walked through the walls beside the brick ruin's doorway, Chapter One's village and Book Two's
	// first-snow village, and the ruins of the Cinderwood, Kessa and the Hallowmount): a wall with a doorway gets a box per
	// pillar, on the pawn channel only, so a body is stopped by the wall and walks through the doorway. The scanned mesh's
	// own surface is the only collision it has, and a capsule slid along it; a box is the most dependable shape on a phone.
	// The pillars are found by tracing the mesh itself through its thickness along the wall (LGCore::PropRules::ArchPillars);
	// the camera, the chains and every gameplay trace ignore the boxes
#if !UE_BUILD_SHIPPING
	if (FParse::Param(LGLaunch::Line(), TEXT("devNoArchPillars"))) return;
#endif
	constexpr int32 Samples = 24;
	int32 Arches = 0, Boxes = 0, Fallbacks = 0;
	TArray<UStaticMeshComponent*> Found;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || C->IsA<UInstancedStaticMeshComponent>() || !C->GetStaticMesh() || !C->GetOwner()) continue;
		if (C->GetOwner()->IsA<APawn>() || !LGCore::PropRules::IsDoorArch(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName()))) continue;
		Found.Add(C);
	}
	for (UStaticMeshComponent* C : Found)
	{
		const FBox L = C->GetStaticMesh()->GetBoundingBox();
		const FTransform X = C->GetComponentTransform();
		const FVector Sc = X.GetScale3D().GetAbs();
		if (Sc.X < KINDA_SMALL_NUMBER || Sc.Y < KINDA_SMALL_NUMBER || Sc.Z < KINDA_SMALL_NUMBER) continue;
		// the wall's length in its world size decides which side it runs along
		const bool bAlongX = (L.Max.X - L.Min.X) * Sc.X >= (L.Max.Y - L.Min.Y) * Sc.Y;
		const float L0 = bAlongX ? L.Min.X : L.Min.Y, L1 = bAlongX ? L.Max.X : L.Max.Y;
		const float D0 = bAlongX ? L.Min.Y : L.Min.X, D1 = bAlongX ? L.Max.Y : L.Max.X;
		const float Height = (L.Max.Z - L.Min.Z) * Sc.Z;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGArchPillars), true);
		std::vector<bool> Solid;
		Solid.reserve(Samples);
		for (int32 I = 0; I < Samples; ++I)
		{
			const float A = L0 + (L1 - L0) * (I + 0.5f) / Samples;
			bool bAll = true;
			// knee and chest height (a wall under 1.7 m is traced at the knee only)
			for (const float Hc : { 60.f, 150.f })
			{
				if (Hc > 60.f && Height < 170.f) continue;
				const float Z = L.Min.Z + Hc / Sc.Z;
				const FVector S = bAlongX ? FVector(A, D0 - 20.f, Z) : FVector(D0 - 20.f, A, Z);
				const FVector E = bAlongX ? FVector(A, D1 + 20.f, Z) : FVector(D1 + 20.f, A, Z);
				FHitResult H;
				if (!C->LineTraceComponent(H, X.TransformPosition(S), X.TransformPosition(E), Q)) { bAll = false; break; }
			}
			Solid.push_back(bAll);
		}
		int32 NSolid = 0;
		for (bool B : Solid) NSolid += B ? 1 : 0;
		if (NSolid == 0 || NSolid == Samples) ++Fallbacks;
		for (const LGCore::PropRules::Box& B : LGCore::PropRules::ArchPillars(L.Min.X, L.Min.Y, L.Min.Z, L.Max.X, L.Max.Y, L.Max.Z, Solid))
		{
			UBoxComponent* P = NewObject<UBoxComponent>(C->GetOwner(), NAME_None, RF_Transient);
			P->SetMobility(EComponentMobility::Movable);
			P->SetupAttachment(C);
			P->SetRelativeLocation(FVector(B.Cx, B.Cy, B.Cz));
			P->SetBoxExtent(FVector(B.Ex, B.Ey, B.Ez), false);
			P->SetHiddenInGame(true);
			P->SetCanEverAffectNavigation(false);
			P->SetCollisionObjectType(ECC_WorldStatic);
			P->SetCollisionResponseToAllChannels(ECR_Ignore);
			P->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			P->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			P->ComponentTags.Add(TEXT("LGArchPillar"));
			P->RegisterComponent();
			++Boxes;
		}
		++Arches;
	}
	UE_LOG(LogLastGod, Log, TEXT("CameraGuard 1.0.35: %d walls with a doorway, %d pillar boxes (%d from the end shares: the mesh could not be traced)"), Arches, Boxes, Fallbacks);
}

static TAutoConsoleVariable<int32> CVarKeptLamp(TEXT("lg.KeptLamp"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-15): a kept shot whose line asks for the talk lamp (a sixth element in the data, lux) has it on the speaker's face. 0: no lamp in any kept shot, as before"), ECVF_Default);

void ULGCameraGuard::KeptLamp(ALGCharacter* Arin, const FLGLine* Line, const FMinimalViewInfo& POV, float Dt)
{
	if (!Line || Line->KeyLux <= 0.f || CVarKeptLamp.GetValueOnGameThread() == 0) return;
	// (the speaker's face; Arin's when the voice has no body here)
	const AActor* On = LGUE3::SpeakerBody(Arin->GetWorld(), Line->Speaker);
	if (!On) On = Arin;
	FVector H, C;
	float Ht = 180.f;
	if (LGUE3::BodyPoints(On, H, C, Ht)) KeyLight(On, H, POV, Dt, Line->KeyLux);
}

void ULGCameraGuard::KeyLight(const AActor* Subject, const FVector& Head, const FMinimalViewInfo& POV, float Dt, float Lux)
{
	// a soft key on the speaker from just above and right of the lens; only light channel 1 (the people), which the
	// subject's body joins for the scene (Arin and the foes are on it already)
	UWorld* W = CameraOwner ? CameraOwner->GetWorld() : nullptr;
	if (!W) return;
	if (!Key)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		Key = W->SpawnActor<APointLight>(POV.Location, FRotator::ZeroRotator, SP);
		if (!Key) return;
		if (UPointLightComponent* P = Cast<UPointLightComponent>(Key->GetLightComponent()))
		{
			P->SetMobility(EComponentMobility::Movable);
			P->SetIntensityUnits(ELightUnits::Candelas);
			P->SetCastShadows(false);
			P->SetLightColor(FLinearColor(1.f, 0.9f, 0.8f));
			P->LightingChannels.bChannel0 = false;
			P->LightingChannels.bChannel1 = true;
			P->SetSourceRadius(40.f);
		}
	}
	TInlineComponentArray<UPrimitiveComponent*> Parts(Subject);
	// (they stayed out of the channel, so the key lit the arm and not the strip: a dark brown band on a light arm, on
	// whoever spoke)
	for (UPrimitiveComponent* C : Parts)
		if (C && (C->IsA<USkeletalMeshComponent>() || C->GetName().StartsWith(TEXT("ForearmSkin_"))) && !C->LightingChannels.bChannel1 && !KeyLit.Contains(C))
		{
			C->LightingChannels.bChannel1 = true;
			C->MarkRenderStateDirty();
			KeyLit.Add(C);
		}
	const FRotationMatrix M(POV.Rotation);
	const FVector At = POV.Location + M.GetUnitAxis(EAxis::Y) * 70.f + M.GetUnitAxis(EAxis::Z) * 60.f;
	const float Dm = FMath::Max(0.5f, FVector::Dist(At, Head) / 100.f);
	Key->SetActorLocation(At);
	Key->SetActorHiddenInGame(false);
	KeyOn = Subject;
	if (UPointLightComponent* P = Cast<UPointLightComponent>(Key->GetLightComponent()))
	{
		// ~6 lux at the face (the looks' suns are 4-8 lux; faces were near-black in the ch10 / ch11 night
		// scenes at 4), out to 2 m past it
		// (Lux is those 6 but where a kept shot's line says otherwise)
		P->SetIntensity(LGCore::SceneLens::LampCandelas(Lux, Dm));
		P->SetAttenuationRadius(Dm * 100.f + 250.f);
		if (InDrumyard(W)) P->SetIntensity(FMath::Clamp(CVarDrumyardKey.GetValueOnGameThread() * Dm * Dm, 1.f, 900.f));
	}
}

const ALGEnemy* ULGCameraGuard::PlayBoss(const ALGCharacter* Arin) const
{
	if (!Arin) return nullptr;
	for (TActorIterator<ALGEnemy> It(Arin->GetWorld()); It; ++It)
		if (It->IsBoss() && !It->IsDead() && !It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) < 4000.f) return *It;
	return nullptr;
}

// ---------------------------------------------------------------- the numbers
void ULGCameraGuard::Measure(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, const FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	APlayerCameraManager* PCM = CameraOwner;
	const bool bCine = D && D->InCutscene();
	const FVector L = POV.Location;
	const float Asp = Aspect();
	Note = FFrameNote();
	Note.bR6Fix = bR6FixFrame;
	Note.bCine = bCine;
	Note.bGuard = bActive;
	Note.bHeadHidden = bHeadHidden;
	FVector AH, AC;
	float AHt = 190.f;
	LGUE3::BodyPoints(Arin, AH, AC, AHt);
	Note.LensHead = FVector::Dist(L, AH);
	Note.Lens = L;
	// the lens buried in a mesh (play or cutscene), what the guard has hidden, effects at Arin's fists
	{
		TArray<const AActor*> Ign = { Arin };
		Note.bBuried = LensInside(W, L, Ign) != nullptr;
		if (Note.bBuried) (bCine ? Numbers.BuriedCineSeconds : Numbers.BuriedPlaySeconds) += Dt;
		Note.Hidden = CineHidden.Num() + VfxHidden.Num() + PropHidden.Num();
		if (const USkeletalMeshComponent* M = Arin->GetMesh())
			for (const TCHAR* Bn : { TEXT("hand_r"), TEXT("hand_l") })
			{
				if (M->GetBoneIndex(Bn) == INDEX_NONE) continue;
				TArray<FSphere> Sph;
				TArray<UNiagaraComponent*> Comps;
				LiveVfx(W, M->GetBoneLocation(Bn), 45.f, nullptr, Sph, &Comps);
				for (const UNiagaraComponent* N : Comps)
				{
					// (on the fist: its middle within 35 cm of the hand, or riding on Arin himself)
					if (FVector::Dist(N->Bounds.Origin, M->GetBoneLocation(Bn)) > 35.f && N->GetAttachmentRootActor() != Arin) continue;
					const FString Nm = N->GetAsset() ? N->GetAsset()->GetName() : TEXT("?");
					if (Nm.Contains(TEXT("Spark")) || Nm.Contains(TEXT("Snow"))) continue;
					++Note.HandFx;
					if (Note.HandFxName.IsEmpty()) Note.HandFxName = Nm;
				}
			}
		if (Note.HandFx && !bCine) Numbers.HandFxSeconds += Dt;
	}
	auto Box = [&](const AActor* A, FVector2D& Mn, FVector2D& Mx)
	{
		const FBox B = LGUE3::BodyBox(A);
		Mn = FVector2D(1e9f);
		Mx = FVector2D(-1e9f);
		bool bAny = false;
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector P((I & 1) ? B.Max.X : B.Min.X, (I & 2) ? B.Max.Y : B.Min.Y, (I & 4) ? B.Max.Z : B.Min.Z);
			FVector2D S;
			if (!LGUE3::Project(P, L, POV.Rotation, POV.FOV, Asp, S)) continue;
			bAny = true;
			const FVector2D U((S.X + 1.f) * 0.5f, (1.f - S.Y) * 0.5f);
			Mn = FVector2D(FMath::Min(Mn.X, U.X), FMath::Min(Mn.Y, U.Y));
			Mx = FVector2D(FMath::Max(Mx.X, U.X), FMath::Max(Mx.Y, U.Y));
		}
		Mn = FVector2D(FMath::Clamp(Mn.X, 0.f, 1.f), FMath::Clamp(Mn.Y, 0.f, 1.f));
		Mx = FVector2D(FMath::Clamp(Mx.X, 0.f, 1.f), FMath::Clamp(Mx.Y, 0.f, 1.f));
		return bAny && Mx.X > Mn.X && Mx.Y > Mn.Y;
	};
	if (bCine)
	{
		Note.Scene = D->GetCutName();
		Note.Shot = ShotIndex;
		const FLGLine* Line = D->CurrentLine();
		if (!Line || Line->Speaker.IsEmpty() || !Numbers.Shots.Num()) return;
		FLGCamStats::FShot& S = Numbers.Shots.Last();
		Note.Speaker = Line->Speaker;
		AActor* Body = LGUE3::SpeakerBody(W, Line->Speaker);
		if (!Body)
		{
			// (a voice, or someone the scene has no body for)
			if (Line->Speaker != TEXT("The fire") && !Line->Speaker.StartsWith(TEXT("A voice"))) S.NoBody.Add(Line->Speaker);
			return;
		}
		Note.Subject = Body->GetName();
		FVector H, C;
		float Ht;
		LGUE3::BodyPoints(Body, H, C, Ht);
		Note.Head = H;
		FVector2D SH;
		const bool bIn = LGUE3::Project(H, L, POV.Rotation, POV.FOV, Asp, SH) && FMath::Abs(SH.X) < 0.92f && FMath::Abs(SH.Y) < 0.70f;
		const bool bClear = !WorldBetween(W, L, H, 0.f, { Body, Arin }) || !WorldBetween(W, L, C, 0.f, { Body, Arin });
		// Arin's own head over the lens in someone else's shot (a blurred head across the frame)
		bool bArinOver = false;
		if (Body != Arin)
		{
			FVector P, Q;
			FMath::SegmentDistToSegmentSafe(L, H, AH, AH, P, Q);
			bArinOver = FVector::Dist(L, AH) < 60.f || (FVector::Dist(P, Q) < 25.f && FVector::Dist(L, AH) < FVector::Dist(L, H));
		}
		const float Dist = FVector::Dist(L, H);
		const float VTan = FMath::Tan(FMath::DegreesToRadians(POV.FOV) * 0.5f) / Asp;
		const float ScreenH = Ht / FMath::Max(1.f, 2.f * Dist * VTan);
		const bool bSeen = bIn && bClear && !bArinOver && ScreenH > 0.06f && Dist > 45.f;
		FVector2D& Sp = S.Spoken.FindOrAdd(Line->Speaker);
		Sp.X += Dt;
		if (bSeen) Sp.Y += Dt;
		S.MinSubjectDist = FMath::Min(S.MinSubjectDist, Dist);
		Note.bSeen = bSeen;
		Box(Body, Note.BoxMin, Note.BoxMax);
		// the face test (what a player sees: the face, turned to the lens, nothing over it, in focus)
		TArray<const AActor*> Others;
		if (Body != Arin) Others.Add(Arin);
		for (const TWeakObjectPtr<AActor>& P : D->GetCutActors()) if (P.IsValid() && P.Get() != Body) Others.Add(P.Get());
		const LGUE3::FFaceSeen F = LGUE3::FaceSeen(W, Body, POV, Asp, Others);
		Note.bFace = F.Seen();
		Note.FaceWhy = F.Why();
		Note.FaceAngle = F.Angle;
		Note.BlurPx = F.BlurPx;
		if (F.Seen()) S.FaceSeenS.FindOrAdd(Line->Speaker) += Dt;
		else
		{
			S.FaceSeenS.FindOrAdd(Line->Speaker);
			TArray<FString> Ws;
			Note.FaceWhy.ParseIntoArray(Ws, TEXT("+"));
			for (const FString& Wy : Ws) Numbers.FaceMiss.FindOrAdd(Wy)++;
		}
		return;
	}
	if (!PCM || PCM->GetViewTarget() != Arin || Arin->IsCinematic()) return;
	// play
	const UCapsuleComponent* Cap = Arin->GetCapsuleComponent();
	const float CapR = Cap ? Cap->GetScaledCapsuleRadius() : 38.f, CapH = Cap ? Cap->GetScaledCapsuleHalfHeight() : 96.f;
	const FVector Feet = Arin->GetActorLocation() - FVector(0.f, 0.f, CapH);
	const bool bInCapsule = FVector::Dist2D(L, Arin->GetActorLocation()) < CapR && L.Z > Feet.Z && L.Z < Feet.Z + CapH * 2.f;
	const bool bInside = Note.LensHead < 35.f || bInCapsule;
	const bool bNear = Note.LensHead < 120.f;
	const bool bBehind = WorldBetween(W, AH, L, 0.f, { Arin });
	Numbers.PlayFrames++;
	Numbers.PlaySeconds += Dt;
	if (bActive) { Numbers.GuardFrames++; Numbers.GuardSeconds += Dt; }
	if (bHeadHidden) Numbers.HeadHiddenFrames++;
	if (bNear) { Numbers.NearFrames++; Numbers.NearSeconds += Dt; }
	auto Episode = [&](bool bOn, float& Gap, int32& Count, int32& Frames, double& Seconds, const TCHAR* What)
	{
		if (bOn)
		{
			Frames++;
			Seconds += Dt;
			if (Gap > 0.3f)
			{
				Count++;
				if (Numbers.Episodes.Num() < 400)
					Numbers.Episodes.Add(FString::Printf(TEXT("%s at %.1f s, Arin (%.0f, %.0f, %.0f), lens %.0f cm from his head"), What, Clock, Arin->GetActorLocation().X, Arin->GetActorLocation().Y, Arin->GetActorLocation().Z, Note.LensHead));
			}
			Gap = 0.f;
		}
		else Gap += Dt;
	};
	Episode(bInside, InsideGap, Numbers.InsideEpisodes, Numbers.InsideFrames, Numbers.InsideSeconds, TEXT("inside"));
	Episode(bBehind, BehindGap, Numbers.BehindEpisodes, Numbers.BehindFrames, Numbers.BehindSeconds, TEXT("behind"));
	// a boss fight: is Arin there to see?
	for (TActorIterator<ALGEnemy> It(W); It; ++It)
	{
		if (!It->IsBoss() || It->IsDead() || It->IsHidden() || FVector::Dist2D(It->GetActorLocation(), Arin->GetActorLocation()) > 4000.f) continue;
		Numbers.BossSeconds += Dt;
		FVector2D SH, SC;
		const bool bIn = LGUE3::Project(AH, L, POV.Rotation, POV.FOV, Asp, SH) && LGUE3::Project(AC, L, POV.Rotation, POV.FOV, Asp, SC) && FMath::Abs(SC.X) < 0.95f && FMath::Abs(SC.Y) < 0.95f;
		const float R = It->GetBodyRadius() * 100.f * 0.85f;
		const FVector Bottom(It->GetActorLocation().X, It->GetActorLocation().Y, It->GetFeetZ() + R);
		const FVector Top(Bottom.X, Bottom.Y, FMath::Max(Bottom.Z, It->GetFeetZ() + It->GetBodyHeight() * 100.f - R));
		const bool bCovered = SegmentHitsCapsule(L, AH, Bottom, Top, R) && SegmentHitsCapsule(L, AC, Bottom, Top, R);
		const bool bWorld = WorldBetween(W, L, AH, 0.f, { Arin, *It }) && WorldBetween(W, L, AC, 0.f, { Arin, *It });
		if (!bIn || bCovered || bWorld) Numbers.BossHiddenSeconds += Dt;
		const float VTan = FMath::Tan(FMath::DegreesToRadians(POV.FOV) * 0.5f) / Asp;
		if (AHt / FMath::Max(1.f, 2.f * FVector::Dist(L, AC) * VTan) < 0.12f) Numbers.BossSmallSeconds += Dt;
		break;
	}
	Box(Arin, Note.BoxMin, Note.BoxMax);
	// Arin's skeleton as a player sees it (the boss's own body capsules over him, the world, the frame's edge)
	{
		TArray<LGUE3::FCapsule> Caps;
		const ALGEnemy* Boss = PlayBoss(Arin);
		// (a giant's capsules a size up, 1.35: the Thornwarden's armour, spines and bracers hid Arin in frames the
		// 1.15 capsules passed as seen)
		if (Boss) LGUE3::BodyCapsules(Boss, Caps, false, Boss->IsGiant() ? 1.35f : 1.f);
		// (and the smoke and fire a player cannot see through)
		TArray<FSphere> Vfx;
		TArray<UNiagaraComponent*> VfxComps;
		LiveVfx(W, Arin->GetActorLocation(), 2500.f, Arin, Vfx, &VfxComps);
		const LGUE3::FBodySeen B = LGUE3::ArinSeen(W, Arin, L, POV.Rotation, POV.FOV, Asp, Caps, 0.98f, 0.98f, false, &Vfx);
		// (which effect is over his chest, for the frame log)
		if (const int32 Vi = VfxOver(Vfx, L, AC); Vi != INDEX_NONE && VfxComps[Vi]->GetAsset())
			Note.VfxName = FString::Printf(TEXT("%s r%.0f"), *VfxComps[Vi]->GetAsset()->GetName(), Vfx[Vi].W);
		// (and the ones the guard hid off his line this frame, "hid:" in the frame log: a hidden one is not
		// seen above, so a working guard left the field as empty as a blind one)
		if (LGUE3::R11On())
			for (const auto& Hv : VfxHidden)
				if (const UNiagaraComponent* N = Hv.Key.Get(); N && N->GetAsset())
					Note.VfxName += FString::Printf(TEXT("%shid:%s"), Note.VfxName.IsEmpty() ? TEXT("") : TEXT(" "), *N->GetAsset()->GetName());
#if !UE_BUILD_SHIPPING
		// QA (-devVfxLog): every live burst within 25 m of Arin twice a second: its bounds, its system's age and the age
		// round 11's first-sighting key gave it, whether it is hidden, and whether it lies on the lens -> chest line
		static const bool bVfxLog = FParse::Param(LGLaunch::Line(), TEXT("devVfxLog"));
		if (bVfxLog && !bCine && (VfxLogClock += Dt) >= 0.5f)
		{
			VfxLogClock = 0.f;
			FString Line;
			for (TObjectIterator<UNiagaraComponent> It; It; ++It)
			{
				UNiagaraComponent* N = *It;
				if (!N || N->GetWorld() != W || !N->IsRegistered() || !N->IsActive() || !N->GetAsset()) continue;
				const FBoxSphereBounds& Bd = N->Bounds;
				if (FVector::Dist(Bd.Origin, Arin->GetActorLocation()) > 2500.f + Bd.SphereRadius) continue;
				const FNiagaraSystemInstanceControllerPtr Ctl = N->GetSystemInstanceController();
				const float Age = Ctl.IsValid() && Ctl->IsValid() ? Ctl->GetAge() : -1.f;
				const float R = FMath::Min(Bd.SphereRadius, static_cast<float>(Bd.BoxExtent.GetMax()));
				const TArray<FSphere> One = { FSphere(Bd.Origin, FMath::Min(R * 0.5f, 250.f)) };
				Line += FString::Printf(TEXT(" | %s age %.2f r %.0f d %.0f vis %d hid %d att %d pool %d over %d"), *N->GetAsset()->GetName(), Age, R, static_cast<float>(FVector::Dist(Bd.Origin, Arin->GetActorLocation())),
					N->IsVisible() ? 1 : 0, N->bHiddenInGame ? 1 : 0, N->GetAttachParent() ? 1 : 0, static_cast<int32>(N->PoolingMethod), VfxOver(One, L, AC) != INDEX_NONE ? 1 : 0);
			}
			UE_LOG(LogLastGod, Log, TEXT("VfxLog t=%.2f counted %d%s"), W->GetTimeSeconds(), Vfx.Num(), *Line);
		}
#endif
		Note.Vis = B.Frac();
		Note.VisIn = B.FracIn();
		Numbers.ArinVisSum += B.Frac() * Dt;
		if (B.Frac() < 0.5f) Numbers.ArinHiddenSeconds += Dt;
		if (B.FracIn() < 0.7f) Numbers.ArinCutSeconds += Dt;
		if (Boss)
		{
			Numbers.BossVisSum += B.Frac() * Dt;
			if (B.Frac() < 0.5f) Numbers.BossHidden6Seconds += Dt;
		}
	}
}

// QA (-devProbe=<file.json>): the surfaces straight down through JS points, top first ({"Chapter2": [[x, z, "label"], ...]}
// keyed by a piece of the map's name), then quits: where the ground really is under a scene's keyed cameras and people
void LGUE3::Probe(UWorld* World)
{
	FString File, Text;
	if (!World || !FParse::Value(LGLaunch::Line(), TEXT("devProbe="), File) || !FFileHelper::LoadFileToString(Text, *File)) return;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	const FString Map = World->GetMapName();
	for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : Root->Values)
	{
		if (!Map.Contains(Pair.Key)) continue;
		for (const TSharedPtr<FJsonValue>& V : Pair.Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
			if (P.Num() < 3) continue;
			const FVector At = LG::FromJs(P[0]->AsNumber(), 0.0, P[1]->AsNumber());
			FString Hits;
			FVector From = At + FVector(0, 0, 20000.f);
			FCollisionQueryParams Q(SCENE_QUERY_STAT(LGProbe), true);
			for (int32 N = 0; N < 8; ++N)
			{
				FHitResult Hit;
				if (!World->LineTraceSingleByChannel(Hit, From, At - FVector(0, 0, 20000.f), ECC_Visibility, Q)) break;
				Hits += FString::Printf(TEXT(" %.2f(%s)"), Hit.ImpactPoint.Z / 100.0, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"));
				From = Hit.ImpactPoint - FVector(0, 0, 2.f);
			}
			UE_LOG(LogLastGod, Log, TEXT("LGProbe %s (%.2f, %.2f):%s"), *P[2]->AsString(), P[0]->AsNumber(), P[1]->AsNumber(), *Hits);
		}
	}
	FGenericPlatformMisc::RequestExit(false);
}

void ULGCameraGuard::R36FaceLog(ALGChapterDirector* D, UWorld* W, float Dt, const FMinimalViewInfo& BeforeGrammar, const FMinimalViewInfo& InOutPOV)
{
	if (const FLGLine* FL = D->CurrentLine())
	{
		// (the director keeps one line object and rewrites it: lines are told apart by their text)
		if (FL->Text != R36CheckText)
		{
			R36CheckText = FL->Text; R36LineAge = 0.f;
			// (a before shot still pending from the last line is dropped, the new framing back on)
			if (LGUE3::GSceneFramingHeld) { LGUE3::GSceneFramingHeld = false; R36ShotText.Empty(); }
			AuditPending.Empty();
		}
		else R36LineAge += Dt;
		// scene gate: the same line filmed again with 1.0.37's framing for the before sheet (-devSceneAudit only)
		// (timed from the after shot: the new framing held off 0.15 s later, the before shot 0.7 s after that, the new
		// framing back 0.3 s after the shot)
		if (!AuditPending.IsEmpty() || LGUE3::GSceneFramingHeld) AuditAge += Dt;
		if (!AuditPending.IsEmpty())
		{
			if (!LGUE3::GSceneFramingHeld && AuditAge >= 0.15f) { LGUE3::GSceneFramingHeld = true; R36ShotText.Empty(); }
			else if (LGUE3::GSceneFramingHeld && AuditAge >= 0.85f)
			{
				FScreenshotRequest::RequestScreenshot(AuditPending, false, false);
				AuditPending.Empty();
			}
		}
		else if (LGUE3::GSceneFramingHeld && AuditAge >= 1.15f) { LGUE3::GSceneFramingHeld = false; R36ShotText.Empty(); }
		if (R36LineAge >= 0.4f && R36LoggedText != FL->Text)
			if (const AActor* Sp = LGUE3::SpeakerBody(W, FL->Speaker))
			{
				R36LoggedText = FL->Text;
				float FB = 0.f, FA = 0.f, TB = -1.f, TA = -1.f; bool OnB = false, OnA = false, OcB = false, OcA = false;
				const bool bB = R36FaceOk(Sp, BeforeGrammar, FB, OnB, OcB, TB), bA = R36FaceOk(Sp, InOutPOV, FA, OnA, OcA, TA);
				++FaceLines; FacePassBefore += bB ? 1 : 0; FacePassAfter += bA ? 1 : 0;
				FaceRows.Add(FString::Printf(TEXT("%s|%s|%s|before %s %.0f%% occ %d toward %.2f|after %s %.0f%% occ %d toward %.2f|aspect %.2f"), *D->GetCutName(), *FL->Speaker, *FL->Text.Left(28),
					bB ? TEXT("PASS") : TEXT("FAIL"), FB * 100.f, OcB ? 1 : 0, TB, bA ? TEXT("PASS") : TEXT("FAIL"), FA * 100.f, OcA ? 1 : 0, TA, Aspect()));
				AuditLine(D, W, Sp, InOutPOV, bA, FA, OnA, OcA, TA);
#if !UE_BUILD_SHIPPING
				if ((FL->bKeyed || FL->bWide) && FParse::Param(LGLaunch::Line(), TEXT("devDrumAudit")))
					UE_LOG(LogLastGod, Log, TEXT("DrumRelease,%s,%d,%d"), *FL->Voice, R36KeyedOk ? 1 : 0, Key && !Key->IsHidden() ? 1 : 0);
#endif
				UE_LOG(LogLastGod, Log, TEXT("FaceCheck %s '%s' (%s): before %s (on %d, %.0f%%, occluded %d, toward %.2f) after %s (on %d, %.0f%%, occluded %d, toward %.2f) aspect %.2f; pass %d/%d before, %d/%d after"),
					*D->GetCutName(), *FL->Text.Left(28), *FL->Speaker, bB ? TEXT("PASS") : TEXT("FAIL"), OnB ? 1 : 0, FB * 100.f, OcB ? 1 : 0, TB,
					bA ? TEXT("PASS") : TEXT("FAIL"), OnA ? 1 : 0, FA * 100.f, OcA ? 1 : 0, TA, Aspect(), FacePassBefore, FaceLines, FacePassAfter, FaceLines);
			}
	}
}

// the Drumback's body for the shot grammar: it is no person and the grammar's lens has no collision probe, so in
// LS_B2C1_DrumFree a close-up lens stood inside its hide for a whole line and it walked through another. Its own size
// (Db::BeastHalfLength, BeastHalfWidth, 2.5 m high) 30 cm larger, in its own frame (its meshes' bounds, with the drums,
// the mace and the animation's slack, took in every lens near it)
static bool InBeast(const UWorld* W, const FVector& Lens, const FVector& To)
{
	const ALGDrumback* Db = W ? ALGDrumback::Find(W) : nullptr;
	if (!Db || Db->IsHidden()) return false;
	namespace Dc = LGCore::Drumback;
	const FBox Body(FVector(-Dc::BeastHalfLength * 100.f - 30.f, -Dc::BeastHalfWidth * 100.f - 30.f, 0.f), FVector(Dc::BeastHalfLength * 100.f + 30.f, Dc::BeastHalfWidth * 100.f + 30.f, 250.f));
	const FTransform T = Db->GetActorTransform();
	const FVector A = T.InverseTransformPosition(Lens), B = T.InverseTransformPosition(To);
	return Body.IsInside(A) || FMath::LineBoxIntersection(Body, A, B, B - A);
}

static TAutoConsoleVariable<int32> CVarCloseSet(TEXT("lg.CloseSet"), 1, TEXT("r1049: a speaker's close-up weighs the set behind the face and props across the frame (LGCore::TwoShot::SetScore); 0: as before"), ECVF_Default);

bool ULGCameraGuard::KeyedLineHolds(ALGChapterDirector* D, const FMinimalViewInfo& POV)
{
	// judged once per line of a scene, on the view it is given as the line starts (in a sequence, the keyed view
	// itself, before any repair moved it: Cine's face-side swing put "Go on"'s lens at the beast's nose, then judged it hidden)
	const FLGLine* Ln = D ? D->FramingLine() : nullptr;
	if (!Ln || (!Ln->bKeyed && !Ln->bWide)) return false;
	AActor* Sp = LGUE3::SpeakerBody(D->GetWorld(), Ln->Speaker);
	if (!Sp) return false;
	const FString LineKey = D->GetCutName() + TEXT("|") + Ln->Text;
	if (R36KeyedText != LineKey)
	{
		float Frac = 0.f, Toward = 0.f;
		bool bOn = false, bOcc = false;
		R36KeyedText = LineKey;
		R36KeyedOk = R36FaceOk(Sp, POV, Frac, bOn, bOcc, Toward);
		// (a "wide" line's shot is of what the line is about, the speaker in it: kept while the speaker's head is on screen)
		if (Ln->bWide) R36KeyedOk = bOn;
		// (a game that begins at a beat of talk: in its scene's first moment Arin is still low in his play stance, his head out
		// of a picture made for a man who stands. The shot stands, and is judged when he does)
		if (!R36KeyedOk && !bOn && LGCore::SceneLens::StillRising(D->GetSceneTime() - D->GetSceneOpenedAt())) { R36KeyedText.Empty(); return true; }
		// a kept view has the speaker's head off the edge and Arin's back at most 15% of the frame's width
		if (R36KeyedOk && CVarCloseSet.GetValueOnGameThread() != 0)
		{
			FVector SHd, SCh, AHd, ACh;
			float SHt = 180.f, AHt = 180.f;
			FVector2D SP, AP;
			const AActor* Ar = UGameplayStatics::GetPlayerPawn(D->GetWorld(), 0);
			if (LGUE3::BodyPoints(Sp, SHd, SCh, SHt) && LGUE3::Project(SHd, POV.Location, POV.Rotation, POV.FOV, Aspect(), SP) && FMath::Abs(SP.X) > 0.6f) R36KeyedOk = false;
			if (R36KeyedOk && Ar && Ar != Sp && LGUE3::BodyPoints(Ar, AHd, ACh, AHt) && LGUE3::Project(AHd, POV.Location, POV.Rotation, POV.FOV, Aspect(), AP))
			{
				const FVector Fw = POV.Rotation.Vector();
				const double Fore = LGCore::TwoShot::ForeWidth(AP.X, FVector::DotProduct(AHd - POV.Location, Fw), FVector::DotProduct(SHd - POV.Location, Fw), POV.FOV, AHt / 180.0);
				if (Fore > LGCore::TwoShot::ListenerWidthMax) R36KeyedOk = false;
			}
		}
		UE_LOG(LogLastGod, Log, TEXT("CamR36: %s shot for \"%s\" %s (on %d, %.0f%%, occluded %d, toward %.2f; lens %s, %s, speaker at %s)"), Ln->bWide ? TEXT("wide") : TEXT("keyed"), *Ln->Text.Left(28), R36KeyedOk ? TEXT("kept") : TEXT("replaced"), bOn ? 1 : 0, Frac * 100.f, bOcc ? 1 : 0, Toward, *POV.Location.ToCompactString(), *POV.Rotation.ToCompactString(), *Sp->GetActorLocation().ToCompactString());
	}
	return R36KeyedOk;
}

bool ULGCameraGuard::R36FaceOk(const AActor* Sp, const FMinimalViewInfo& V, float& OutFrac, bool& bOnScreen, bool& bOccluded, float& OutToward) const
{
	FVector H, C;
	float Ht = 180.f;
	OutFrac = 0.f; bOnScreen = false; bOccluded = true;
	if (!Sp || !LGUE3::BodyPoints(Sp, H, C, Ht)) return false;
	FVector2D SH, SC, ST;
	const FVector Top = H + FVector(0, 0, 14.f);
	if (!LGUE3::Project(H, V.Location, V.Rotation, V.FOV, Aspect(), SH) || !LGUE3::Project(C, V.Location, V.Rotation, V.FOV, Aspect(), SC) || !LGUE3::Project(Top, V.Location, V.Rotation, V.FOV, Aspect(), ST)) return false;
	// the letterbox (2.39:1 inside the 20:9 frame) leaves about 93% of the height; the face inside it
	bOnScreen = FMath::Abs(SH.X) < 0.92f && FMath::Abs(SH.Y) < 0.86f;
	OutFrac = FMath::Abs(ST.Y - SC.Y) * 0.5f;
	const AActor* Arin = UGameplayStatics::GetPlayerPawn(Sp->GetWorld(), 0);
	bOccluded = WorldBetween(Sp->GetWorld(), V.Location, H, 0.f, { Sp, Arin });
	// the face toward the lens: the head's forward. the line to the lens over 0.2 (passed the back of
	// the father's head), and the eyes in the frame with nothing in front of them
	FVector Eye, Face;
	float Sc = 1.f;
	OutToward = -1.f;
	bool bEyes = false;
	if (LGUE3::EyePoint(Sp, Eye, Face, Sc))
	{
		OutToward = FVector::DotProduct(Face, (V.Location - Eye).GetSafeNormal());
		FVector2D SE;
		// (and no other body in the way: the kneeling Arin's fur filled the father's dying shots and passed)
		TArray<LGUE3::FCapsule> Bodies;
		if (Sp != Arin) LGUE3::BodyCapsules(Arin, Bodies, false, 1.35f);
		else if (const AActor* O = R36OtherSpeaker.Get()) LGUE3::BodyCapsules(O, Bodies, false, 1.35f);
		LGUE3::BodyCapsules(Sp, Bodies, true, 1.2f);
		bool bInside = false;
		for (const LGUE3::FCapsule& Cp : Bodies) bInside |= FMath::PointDistToSegment(V.Location, Cp.A, Cp.B) < Cp.R + 10.f;
		// (an over-the-shoulder lens stands by the listener by design: his capsules judge it, not his world-aligned
		// box, which for a body turned 45 degrees with a fur cape is far wider than he is and called clear faces blocked)
		const bool bOts = R36OtsListener.IsValid() && FVector::Dist(V.Location, R36Lens) < 1.f;
		if (const AActor* Ob = Sp != Arin ? Arin : R36OtherSpeaker.Get(); Ob && !bOts)
			if (FBox Bx = LGUE3::BodyBox(Ob); Bx.IsValid)
			{
				Bx = Bx.ExpandBy(10.f);
				bInside |= Bx.IsInside(V.Location) || FMath::LineBoxIntersection(Bx, V.Location, Eye, Eye - V.Location);
			}
		bOccluded |= bInside || LGUE3::SegmentBlocked(V.Location, Eye, Bodies, 4.f);
		bEyes = LGUE3::Project(Eye, V.Location, V.Rotation, V.FOV, Aspect(), SE) && FMath::Abs(SE.X) < 0.92f && FMath::Abs(SE.Y) < 0.86f
			&& !WorldBetween(Sp->GetWorld(), V.Location, Eye, 0.f, { Sp, Arin });
	}
	bOccluded |= InBeast(Sp->GetWorld(), V.Location, H);
	return bOnScreen && !bOccluded && OutFrac >= 0.25f && bEyes && OutToward > 0.2f;
}

// shot grammar. Rules, per line, for every scene:
//   speaker   a medium close-up at eye level: the lens 1.6 m (scaled by the body's height) off the speaker's face, on the
//             scene's side of the line between speaker and listener (chosen at the scene's first line and kept: the
//             180-degree rule, so the two never swap sides), turned 30 degrees off the speaker's facing so it is an
//             over-the-shoulder two-shot when the listener stands near; the eyes on the upper third; a face key light.
//             A speaker lying down: the same from the side, 25 cm over his face, never from above.
//   boss      the scene's opening (no line yet) stays the keyed wide establishing shot; the boss's lines are a low
//             angle: the lens at chest height, 1.1 body-heights out, looking up at the face (at most 14 degrees).
//   listener  0.8 s after a speaker's line ends, a reaction close-up on Arin (or on the speaker when Arin spoke).
// The lens is kept out of walls (a clear line to the face, else the next of five yaw offsets).
// 1.0.49: a line with a listener in the scene filmed as a two-shot when the over-the-shoulder lens cannot take it (0: the
// solo close-ups as before, for the scene gate's before run on the same build)
static TAutoConsoleVariable<int32> CVarLineTwoShot(TEXT("lg.LineTwoShot"), 1, TEXT("1: a spoken line with a listener keeps both in the frame (LGCore::TwoShot); 0: the speaker's solo close-up as before"), ECVF_Default);

static TAutoConsoleVariable<int32> CVarTwoShotMiddle(TEXT("lg.TwoShotMiddle"), 1, TEXT("1.0.50: a shot of two talkers is opened until both heads stand well inside the frame (LGCore::TwoShot::Middle); 0: just wide enough for the two, their heads at its edges, as 1.0.49"), ECVF_Default);

bool ULGCameraGuard::R36TwoShot(ALGCharacter* Arin, AActor* Subject, const AActor* Other, FVector& OutLens, FRotator& OutRot, float& OutFov)
{
	namespace TS = LGCore::TwoShot;
	UWorld* W = Arin->GetWorld();
	auto ToV = [](const FVector& P) { return TS::V3{ P.X, P.Y, P.Z }; };
	auto Make = [&ToV](const AActor* A, TS::Body& B)
	{
		FVector H, C;
		float Ht = 180.f;
		if (!A || !LGUE3::BodyPoints(A, H, C, Ht)) return false;
		FVector Eye = H, Face = A->GetActorForwardVector();
		float Sc = 1.f;
		if (!LGUE3::EyePoint(A, Eye, Face, Sc)) { Eye = H; Face = A->GetActorForwardVector(); }
		const FBox Bx = LGUE3::BodyBox(A);
		const ALGEnemy* E = Cast<ALGEnemy>(A);
		B.Head = ToV(H); B.Chest = ToV(C); B.Eye = ToV(Eye); B.Face = TS::Unit(ToV(Face)); B.Height = Ht;
		// (lying as the line camera judges it: the head within 55 cm of the body's lowest point, or the propped father)
		B.bLying = !(E && E->IsBoss()) && (A->ActorHasTag(TEXT("LGFatherPropped")) || (Bx.IsValid && H.Z - Bx.Min.Z < 55.f));
		return true;
	};
	TS::Body S, L;
	if (!Make(Subject, S) || !Make(Other, L)) return false;
	// the bodies: the lens inside neither, and neither in the way of the speaker's eyes or of the listener's head; the
	// listener's whole bounds too, as R36FaceOk judges a face behind him
	TArray<LGUE3::FCapsule> SpBody, SpArms, LiBody;
	LGUE3::BodyCapsules(Subject, SpBody, false, 1.2f);
	LGUE3::BodyCapsules(Subject, SpArms, true, 1.2f);
	LGUE3::BodyCapsules(Other, LiBody, false, 1.35f);
	FBox LiBox = LGUE3::BodyBox(Other);
	if (LiBox.IsValid) LiBox = LiBox.ExpandBy(10.f);
	const FVector SEye(S.Eye.X, S.Eye.Y, S.Eye.Z), LHead(L.Head.X, L.Head.Y, L.Head.Z);
	auto LensClear = [&](const TS::V3& LV)
	{
		const FVector Lens(LV.X, LV.Y, LV.Z);
		for (const TArray<LGUE3::FCapsule>* Caps : { &SpBody, &LiBody })
			for (const LGUE3::FCapsule& Cp : *Caps)
				if (FMath::PointDistToSegment(Lens, Cp.A, Cp.B) < Cp.R + 20.f) return false;
		if (LiBox.IsValid && (LiBox.IsInside(Lens) || FMath::LineBoxIntersection(LiBox, Lens, SEye, SEye - Lens))) return false;
		if (LGUE3::SegmentBlocked(Lens, SEye, LiBody, 4.f) || LGUE3::SegmentBlocked(Lens, SEye, SpArms, 4.f) || LGUE3::SegmentBlocked(Lens, LHead, SpBody, 4.f)) return false;
		// (and not inside a rock: a line that starts inside a mesh meets none of its faces, so the lines below pass a lens
		// buried in a cliff; s3's Sledge start was a frame of rock)
		if (LensInWall(W, Lens, Arin) || LensInside(W, Lens, { Arin, Subject, Other })) return false;
		if (WorldBetween(W, Lens, SEye, 0.f, { Arin, Subject }) || WorldBetween(W, Lens, LHead, 0.f, { Arin, Subject, Other })) return false;
		// (and room behind the lens: not pressed to a wall or into the ground)
		return !WorldBetween(W, Lens, Lens + (Lens - SEye).GetSafeNormal() * 30.f, 0.f, { Arin, Subject, Other });
	};
	// the scene's side, kept along the line from Arin to the other one whoever speaks (shot and reverse shot on one side)
	const float ArinWay = Subject == Arin ? 1.f : -1.f;
	TS::Shot Shot;
	int32 Tried = 0;
	const double Gap = TS::Len(TS::V3{ L.Head.X - S.Head.X, L.Head.Y - S.Head.Y, 0.0 }) / 100.0;
	if (!TS::Best(S, L, Aspect(), R36TwoSide * ArinWay, LensClear, Shot, &Tried, CVarTwoShotMiddle.GetValueOnGameThread() != 0))
	{
		auto Pose = [](const TS::Body& B, const AActor* A)
		{
			const FBox Bx = LGUE3::BodyBox(A);
			const double Fz = Bx.IsValid ? Bx.Min.Z : B.Head.Z - B.Height;
			return FString::Printf(TEXT("head %.0f chest %.0f eye %.0f over its lowest point, height %.0f, facing (%.2f, %.2f, %.2f)%s"), B.Head.Z - Fz, B.Chest.Z - Fz, B.Eye.Z - Fz, B.Height, B.Face.X, B.Face.Y, B.Face.Z, B.bLying ? TEXT(", lying") : TEXT(""));
		};
		UE_LOG(LogLastGod, Log, TEXT("CamR36: no two-shot of %s with %s (%.1f m apart, %d lenses frame both, none clear): the solo shot; speaker %s; listener %s"), *Subject->GetName(), *Other->GetName(), Gap, Tried, *Pose(S, Subject), *Pose(L, Other));
		return false;
	}
	if (R36TwoSide == 0.f)
	{
		const TS::V3 Axis = TS::Unit(TS::V3{ L.Head.X - S.Head.X, L.Head.Y - S.Head.Y, 0.0 });
		R36TwoSide = (TS::Dot(Shot.Vw.Lens - S.Head, TS::V3{ -Axis.Y, Axis.X, 0.0 }) >= 0.0 ? 1.f : -1.f) * ArinWay;
	}
	OutLens = FVector(Shot.Vw.Lens.X, Shot.Vw.Lens.Y, Shot.Vw.Lens.Z);
	OutRot = FRotator(static_cast<float>(Shot.Vw.Pitch), static_cast<float>(Shot.Vw.Yaw), 0.f);
	OutFov = static_cast<float>(Shot.Vw.Fov);
	UE_LOG(LogLastGod, Log, TEXT("CamR36: %s two-shot with %s%s (%.1f m apart): lens %s pitch %.1f fov %.0f, face %.0f%% toward %.2f, speaker at (%.2f, %.2f), listener at (%.2f, %.2f), %s side, %d lenses framed both"),
		*Subject->GetName(), *Other->GetName(), L.bLying ? TEXT(" (lying)") : TEXT(""), Gap, *OutLens.ToCompactString(), Shot.Vw.Pitch, Shot.Vw.Fov, Shot.Span * 100.0, Shot.Toward,
		Shot.SpX, Shot.SpY, Shot.LiX, Shot.LiY, Shot.bSide ? TEXT("the scene's") : TEXT("the other"), Tried);
	return true;
}

// the one re-judging of a solo close-up's set per line (R36SpeakerShot)
static FString GSetRecheckKey;
static double GSetRecheckAt = 0.0;
static int32 GSetRechecks = 0;

// what stands round a speaker's close-up: the scenery props and other people near the speaker (bounds, drawn,
// with or without collision; no walls or ground larger than 4 m) and the set's lights within 25 m
struct FCloseSetScene { TArray<FBox> Props; TArray<TPair<FVector, FString>> Lights; TArray<FString> PropNames; };
// (every actor of the map, and every instance of its sets, was walked again on each retry of a
// line.) The line's gather: which lights and bodies there are, and the boxes of the ones that cannot move. Where the
// others stand, what is hidden and who is the listener are read afresh at each use: a prop still on its way to its place
// as the line starts is judged where it is now
struct FCloseSetGather
{
	struct FBody { TWeakObjectPtr<const UPrimitiveComponent> C; FBox Fixed; };
	TWeakObjectPtr<const UWorld> World;
	FString Line;
	int32 Actors = 0;
	FVector At = FVector::ZeroVector;
	TArray<TWeakObjectPtr<const ULightComponent>> Lights;
	TArray<FBody> Bodies; // (Fixed not valid: it can move, its box is worked out at use)
};
static FCloseSetGather GSetGather;

static bool CloseSetSized(const FBox& Bx) { const double M = Bx.GetSize().GetMax(); return M <= 400.0 && M >= 15.0; }

static void CloseSetGather(const UWorld* W, const FString& Line, const FVector& Head)
{
	FCloseSetGather& G = GSetGather;
	const int32 Actors = W->GetActorCount();
	if (LGCore::TwoShot::SetGatherHolds(G.World.Get() == W && G.Line == Line, G.Actors == Actors, FVector::Dist(G.At, Head))) return;
	const double T0 = FPlatformTime::Seconds();
	G = FCloseSetGather();
	G.World = W;
	G.Line = Line;
	G.Actors = Actors;
	G.At = Head;
	const double Slack = LGCore::TwoShot::SetGatherSlackCm;
	for (TActorIterator<AActor> It(const_cast<UWorld*>(W)); It; ++It)
	{
		const AActor* A = *It;
		if (!A || A->IsA<AController>()) continue;
		A->ForEachComponent<ULightComponent>(false, [&G](const ULightComponent* Lc)
		{
			if (!Lc->IsA<UDirectionalLightComponent>() && !Lc->IsA<USkyLightComponent>()) G.Lights.Add(Lc);
		});
		A->ForEachComponent<UPrimitiveComponent>(false, [&G, &Head, Slack](const UPrimitiveComponent* Pc)
		{
			auto Fixed = [&G, &Head, Slack, Pc](const FBox& Bx)
			{
				if (CloseSetSized(Bx) && Bx.ComputeSquaredDistanceToPoint(Head) <= FMath::Square(600.0 + Slack)) G.Bodies.Add({ Pc, Bx });
			};
			// (the village's props are instanced: one component's bounds span the whole set, so each instance is counted)
			if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(Pc))
			{
				if (!Ism->GetStaticMesh() || Ism->Bounds.GetBox().ComputeSquaredDistanceToPoint(Head) > FMath::Square(600.0 + Slack)) return;
				const FBox Local = Ism->GetStaticMesh()->GetBoundingBox();
				for (int32 I = 0; I < Ism->GetInstanceCount(); ++I)
				{
					FTransform Tr;
					if (Ism->GetInstanceTransform(I, Tr, true) && FVector::DistSquared(Tr.GetLocation(), Head) < FMath::Square(900.0 + Slack)) Fixed(Local.TransformBy(Tr));
				}
				return;
			}
			if (!Pc->IsA<UStaticMeshComponent>() && !Pc->IsA<USkeletalMeshComponent>()) return;
			if (Pc->Mobility == EComponentMobility::Movable) G.Bodies.Add({ Pc, FBox(ForceInit) });
			else Fixed(Pc->CalcBounds(Pc->GetComponentTransform()).GetBox());
		});
	}
	UE_LOG(LogLastGod, Log, TEXT("CamR36: the set round the line gathered: %d lights, %d bodies of %d actors in %.2f ms"), G.Lights.Num(), G.Bodies.Num(), Actors, (FPlatformTime::Seconds() - T0) * 1000.0);
}

static void CloseSetScene(const UWorld* W, const FString& Line, const FVector& Head, const AActor* Arin, const AActor* Subject, FCloseSetScene& Out, const AActor* Listener = nullptr)
{
	CloseSetGather(W, Line, Head);
	// (other scene people and pawns count too, with what they hold: a scene body behind Saska filled the left third of her first
	// close-up, and a third person between the lens and the face is a cut-in frame; the listener does not)
	auto Counts = [&](const AActor* A) { return A && A != Arin && A != Subject && A != Listener && !A->IsHidden(); };
	for (const TWeakObjectPtr<const ULightComponent>& L : GSetGather.Lights)
	{
		const ULightComponent* Lc = L.Get();
		if (Lc && Counts(Lc->GetOwner()) && Lc->IsVisible() && Lc->Intensity > 0.f && FVector::DistSquared(Lc->GetComponentLocation(), Head) < FMath::Square(2500.f))
			Out.Lights.Add({ Lc->GetComponentLocation(), Lc->GetOwner()->GetName() });
	}
	for (const FCloseSetGather::FBody& B : GSetGather.Bodies)
	{
		const UPrimitiveComponent* Pc = B.C.Get();
		if (!Pc || !Counts(Pc->GetOwner()) || !Pc->IsVisible() || Pc->bHiddenInGame) continue;
		// (the bounds worked out from where the part is now: the scene's spawned bodies kept their spawn-time bounds at
		// the world's origin, and the shield beside Saska was counted 4 m away)
		const FBox Bx = B.Fixed.IsValid ? B.Fixed : Pc->CalcBounds(Pc->GetComponentTransform()).GetBox();
		if (!CloseSetSized(Bx) || Bx.ComputeSquaredDistanceToPoint(Head) > FMath::Square(600.f)) continue;
		Out.Props.Add(Bx);
		Out.PropNames.Add(Pc->GetOwner()->GetName());
	}
}

// the set behind and around a close-up from Lens looking at Look: the depth past the head, the side rays blocked by
// scenery nearer than the speaker, the set's lights in the frame behind, the props between or beside, scored by LGCore::TwoShot::SetScore
static float CloseSet(const UWorld* W, const FVector& Lens, const FVector& Look, const FVector& Head, const AActor* Arin, const AActor* Subject, float Aspect, const FCloseSetScene& Sc, float Toward = 1.f, double* OutProp = nullptr)
{
	namespace TS = LGCore::TwoShot;
	static const bool bLog = FParse::Param(LGLaunch::Line(), TEXT("devCamFrameLog"));
	const FVector Fwd = (Head - Lens).GetSafeNormal();
	FHitResult Hit;
	double Back = TS::SetDepthFullCm;
	const FVector From = Head + Fwd * 40.f;
	if (WorldBetween(W, From, From + Fwd * static_cast<float>(TS::SetDepthFullCm), 0.f, { Arin, Subject }, &Hit)) Back = Hit.Distance;
	const FRotator R = (Look - Lens).Rotation();
	const FMatrix M = FRotationMatrix(R);
	const FVector F = M.GetUnitAxis(EAxis::X), Rt = M.GetUnitAxis(EAxis::Y), Up = M.GetUnitAxis(EAxis::Z);
	const float T = FMath::Tan(FMath::DegreesToRadians(40.f) * 0.5f), VT = T / FMath::Max(1.f, Aspect);
	const float HeadDepth = FVector::DotProduct(Head - Lens, F);
	const float Reach = FVector::Dist(Lens, Head) * 0.95f;
	int32 Clutter = 0;
	for (const auto& Ray : TS::SetRays)
	{
		const FVector D = (F + Rt * (static_cast<float>(Ray[0]) * T) + Up * (static_cast<float>(Ray[1]) * VT)).GetSafeNormal();
		if (WorldBetween(W, Lens, Lens + D * Reach, 0.f, { Arin, Subject })) ++Clutter;
	}
	// the set's lights in the frame, behind the speaker and seen from the lens
	int32 Lights = 0;
	for (const TPair<FVector, FString>& Lt : Sc.Lights)
	{
		const FVector D = Lt.Key - Lens;
		const float Z = FVector::DotProduct(D, F);
		if (Z < HeadDepth + 100.f) continue;
		if (FMath::Abs(FVector::DotProduct(D, Rt)) > Z * T * 0.95f || FMath::Abs(FVector::DotProduct(D, Up)) > Z * VT * 0.95f) continue;
		if (WorldBetween(W, Lens, Lt.Key - D.GetSafeNormal() * 60.f, 0.f, { Arin, Subject })) continue;
		++Lights;
	}
	// the props between the lens and the face: the widest share of the frame's width one covers
	double PropShare = 0.0;
	FString PropName;
	for (int32 I = 0; I < Sc.Props.Num(); ++I)
	{
		const FBox& Bx = Sc.Props[I];
		float MinX = 2.f, MaxX = -2.f, MinY = 2.f, MaxY = -2.f, Near = 1e9f;
		bool bBehind = false;
		for (int32 Ci = 0; Ci < 8; ++Ci)
		{
			const FVector P((Ci & 1) ? Bx.Max.X : Bx.Min.X, (Ci & 2) ? Bx.Max.Y : Bx.Min.Y, (Ci & 4) ? Bx.Max.Z : Bx.Min.Z);
			const FVector D = P - Lens;
			const float Z = FVector::DotProduct(D, F);
			if (Z < 5.f) { bBehind = true; break; }
			Near = FMath::Min(Near, Z);
			const float X = FVector::DotProduct(D, Rt) / (Z * T), Y = FVector::DotProduct(D, Up) / (Z * VT);
			MinX = FMath::Min(MinX, X); MaxX = FMath::Max(MaxX, X); MinY = FMath::Min(MinY, Y); MaxY = FMath::Max(MaxY, Y);
		}
		// (in front of the face, beside it, or a large one behind it: the "shield" at Saska's shoulder was a scene body
		// parked at the world's origin 6.7 m behind her, filling the frame's height and its left third)
		const float CenterDepth = FVector::DotProduct(Bx.GetCenter() - Lens, F);
		if (bBehind || CenterDepth > HeadDepth + static_cast<float>(TS::SetPropBehindCm)) continue;
		if (MaxY < -1.f || MinY > 1.f) continue;
		double Share = FMath::Max(0.f, FMath::Min(MaxX, 1.f) - FMath::Max(MinX, -1.f)) * 0.5;
		if (CenterDepth > HeadDepth + 60.f) Share = Share >= TS::SetPropBehindMin && Bx.GetSize().Z >= TS::SetPropBehindTallCm ? Share * TS::SetPropBehindWeight : 0.0;
		if (Share > PropShare) { PropShare = Share; PropName = Sc.PropNames[I]; }
	}
	if (bLog) UE_LOG(LogLastGod, Log, TEXT("CamR36 set: lens %s back %.0f (%s) clutter %d lights %d prop %.2f (%s of %d)"), *Lens.ToCompactString(), Back, *GetNameSafe(Hit.GetActor()), Clutter, Lights, PropShare, *PropName, Sc.Props.Num());
	if (OutProp) *OutProp = PropShare;
	// (the set's worth only for a lens the face is turned to: Arin's yard line swung to his profile for a lit wall)
	if (Toward < static_cast<float>(TS::SetFaceToward)) return static_cast<float>(TS::SetScore(0.0, Clutter, 0, PropShare));
	return static_cast<float>(TS::SetScore(Back, Clutter, Lights, PropShare));
}

bool ULGCameraGuard::R36SpeakerShot(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV)
{
	if (!ALGEnemy::R36Combat() || !D) return false;
	UWorld* W = Arin->GetWorld();
	if (D->GetCutName() != R36Scene) { R36Scene = D->GetCutName(); R36Side = 0.f; R36TwoSide = 0.f; R36ReactLeft = 0.f; R36LastSpeaker.Reset(); R36OtherSpeaker.Reset(); R36ShotText.Empty(); }
	// (the scene audit: Arin's "Father! Don't die!" opens the awakening before the father says a word, so the line
	// had no listener and was a solo close-up with the father off the screen): until someone else speaks, the one Arin
	// talks to is the scene's focal person, the one he was turned to as it began (LGCore::Stage)
	if (!R36OtherSpeaker.IsValid() && CVarLineTwoShot.GetValueOnGameThread() != 0)
		if (AActor* Focal = D->GetSceneFocal(); Focal && Focal != Arin && !Focal->IsHidden()) R36OtherSpeaker = Focal;
	const FLGLine* Ln = D->FramingLine();
	AActor* Sp = Ln ? LGUE3::SpeakerBody(W, Ln->Speaker) : nullptr;
	AActor* Subject = Sp;
	bool bReaction = false;
	if (!Sp)
	{
		// (a voice without a body over a picture of its own, a line marked "wide" or a scene that holds its shots:
		// that picture from its first word, no look at the listener left over from the line before)
		if (Ln && (Ln->bWide || D->HoldsShots()))
		{
			R36ReactLeft = 0.f;
			R36HoldLeft = 0.f;
		}
		// (SK-03: a line marked "keyed" or "wide" by a voice without a body: the sequence's own shot, nothing else)
		if (KeepsOwnShot(Ln, Sp))
		{
			R36ReactLeft = 0.f;
			R36HoldLeft = 0.f;
			R36ShotText.Empty();
			return false;
		}
		// a reaction shot on the listener right after a spoken line
		// (not as the narrator takes over at the end of the father's scene: Arin gets up on those words, and for 0.8 s the lens on
		// his kneeling face showed his belt and his thighs. The wide shot of the two comes at once, chosen in Cine)
		// (nor when the scene is over before it is seen; one begun is looked at to its end)
		const bool bReactFits = CVarKeyedStands.GetValueOnGameThread() == 0 || R36ShotText.StartsWith(TEXT("reaction:")) || LGCore::SceneLens::ReactionFits(D->GetSceneLeft());
		if (!bReactFits) R36ReactLeft = 0.f;
		if (R36ReactLeft > 0.f && R36LastSpeaker.IsValid() && !(Ln && Ln->Speaker.IsEmpty() && D->GetCutName() == TEXT("LS_C1_Awakening")))
		{
			R36ReactLeft -= Dt;
			// (after Arin's line the reaction is on the one he spoke to, not on Arin again)
			Subject = R36LastSpeakerName == TEXT("Arin") ? R36OtherSpeaker.Get() : static_cast<AActor*>(Arin);
			// (nor on somebody who has yet to come up out of the ground)
			if (CVarKeyedStands.GetValueOnGameThread() != 0 && D->StillBelow(Subject)) Subject = nullptr;
			bReaction = Subject != nullptr;
			R36ReactOn = Subject;
		}
		// (the half second between two lines showed the sequence's keyed view, a close-up of fur at the father's
		// side: a gap between lines with no reaction to show holds the scene's last shot, at most 2 s)
		if (!bReaction && !Ln && R36HoldLeft > 0.f && !R36ShotText.IsEmpty())
		{
			R36HoldLeft -= Dt;
			POV.Location = R36Lens;
			POV.Rotation = R36Rot;
			POV.FOV = R36Fov > 0.f ? R36Fov : FMath::Clamp(POV.FOV, 30.f, 50.f);
			bR6FixFrame = true;
			return true;
		}
		// "the narration shot shows someone's legs": a narrator's line over a keyed view from within 2.5 m of Arin that
		// leaves his head off the screen (the raid's "(line)" was a knee-high view of his legs from behind) is filmed
		// as a medium shot of Arin instead: the lens 3.2 m off his chest, 35 degrees off his facing, at shoulder
		// height, his head on the upper third; the keyed wides and landscapes stay) (nor the shot of the altar's fire,
		// "(line)", whoever stands beside the lens; and not a line marked "wide": it is filmed from beside Arin, his
		// head outside it
		if (!bReaction && Ln && !Ln->bWide && Ln->Speaker.IsEmpty() && ALGEnemy::R37Scenes() && !ULGLivingFire::InShot(W, POV.Location, POV.Rotation) && R37NarrationShot(Arin, Ln->Text, POV)) return true;
		if (!bReaction) { R36ShotText.Empty(); return false; }
	}
	else
	{
		// (a line marked "keyed" keeps the sequence's own shot when that shot passes the face check as the line
		// starts: "(line)" on Arin and the beast, "Look at it go" on the old woman and the beast walking
		// off. Judged once per line, so the view does not flip mid-line; no reaction shot or hold after it)
		if (Ln->bKeyed || Ln->bWide)
		{
			if (KeyedLineHolds(D, POV))
			{
				R36ShotText.Empty();
				R36ReactLeft = 0.f;
				R36HoldLeft = 0.f;
				return false;
			}
		}
		R36HoldLeft = 8.f; // (2 s left a 20 s gap between the father's lines on the sequence's keyed views of Arin's thighs)
		R36LastSpeaker = Sp;
		R36LastSpeakerName = Ln->Speaker;
		if (Sp != Arin) R36OtherSpeaker = Sp;
		R36ReactLeft = 0.8f;
	}
	const ALGEnemy* Boss = Cast<ALGEnemy>(Subject);
	const bool bBoss = Boss && Boss->IsBoss();
	const FString ShotKey = bReaction ? FString(TEXT("reaction:")) + R36LastSpeakerName : Ln->Text;
	// (the scene audit: the awakening's first two-shot was chosen on the scene's first frame, and by the time the
	// line was 0.4 s in, the father had sunk into the scene's pose out of the frame and Arin had turned from the lens): a
	// two-shot is checked every 0.2 s while its line plays, and chosen again once the speaker's face or the listener's head
	// has left the frame or the face has turned away (at most every 0.6 s, so a settling pose is not a run of cuts)
	// (and a line with someone else there but no two-shot yet is tried again TS::TwoRetries times over its first 4 s: a scene's first
	// line starts before its sequence has posed the bodies, the father in the awakening among them)
	if (!bR36TwoShot && !bReaction && Subject && ShotKey == R36ShotText && R36TwoRetries > 0 && (R36TwoRetry -= Dt) <= 0.f)
	{
		--R36TwoRetries;
		R36TwoRetry = static_cast<float>(LGCore::TwoShot::TwoRetryWait(R36TwoRetries));
		R36ShotText.Empty();
	}
	// the shield at Saska's shoulder all through her first line): a solo close-up chosen as the scene starts is judged
	// again, up to three times 0.4 s apart on the wall clock (the world's stood still for the scene's first 3.5 s on
	// the Mac and the retries never ran), once the set's props and people have taken their places (the shield was not
	// where it stands yet on the scene's first frame); the same set gives the same lens, no cut
	if (!bR36TwoShot && !bReaction && Subject && ShotKey == R36ShotText && GSetRecheckKey == ShotKey && GSetRechecks > 0
		&& FPlatformTime::Seconds() >= GSetRecheckAt && CVarCloseSet.GetValueOnGameThread() != 0)
	{
		--GSetRechecks;
		GSetRecheckAt = FPlatformTime::Seconds() + 0.4;
		// (chosen again only when the lens it holds now has a prop over the frame: no cut for a set that only shifted)
		FVector SH, SC;
		float SHt = 180.f;
		double Prop = 0.0;
		if (LGUE3::BodyPoints(Subject, SH, SC, SHt))
		{
			FCloseSetScene Sc;
			CloseSetScene(W, ShotKey, SH, Arin, Subject, Sc);
			CloseSet(W, R36Lens, R36Lens + R36Rot.Vector() * 100.f, SH, Arin, Subject, Aspect(), Sc, 1.f, &Prop);
		}
		if (Prop >= LGCore::TwoShot::SetPropRecut)
		{
			UE_LOG(LogLastGod, Log, TEXT("CamR36: the close-up of %s judged again (the set settled): a prop over %.0f%% of the frame"), *Subject->GetName(), Prop * 100.0);
			R36ShotText.Empty();
		}
	}
	if (bR36TwoShot && !bReaction && Subject && ShotKey == R36ShotText && R36TwoOther.IsValid() && (R36TwoCheck -= Dt) <= 0.f)
	{
		R36TwoCheck = 0.2f;
		FVector SH, SC, LH, LC, Eye, Face;
		float SHt = 180.f, LHt = 180.f, Sc = 1.f;
		FVector2D SP(9.f, 9.f), LP(9.f, 9.f);
		const float Fov = R36Fov > 0.f ? R36Fov : 40.f;
		bool bHolds = LGUE3::BodyPoints(Subject, SH, SC, SHt) && LGUE3::BodyPoints(R36TwoOther.Get(), LH, LC, LHt)
			&& LGUE3::Project(SH, R36Lens, R36Rot, Fov, Aspect(), SP) && LGUE3::Project(LH, R36Lens, R36Rot, Fov, Aspect(), LP)
			&& FMath::Abs(SP.X) < 0.9f && FMath::Abs(SP.Y) < 0.86f && FMath::Abs(LP.X) < 0.97f && FMath::Abs(LP.Y) < 0.97f;
		if (bHolds && LGUE3::EyePoint(Subject, Eye, Face, Sc)) bHolds = FVector::DotProduct(Face, (R36Lens - Eye).GetSafeNormal()) > 0.22f;
		if (!bHolds)
		{
			UE_LOG(LogLastGod, Log, TEXT("CamR36: the two-shot of %s lost its frame as they moved (speaker at %.2f, %.2f; listener at %.2f, %.2f): chosen again"), *Subject->GetName(), SP.X, SP.Y, LP.X, LP.Y);
			R36ShotText.Empty();
			R36TwoCheck = 0.6f;
		}
	}
	if (ShotKey != R36ShotText || !Subject)
	{
		// (a line chosen again, on the retries or the set's re-judging, not the line's first choice)
		const bool bSameLine = GSetRecheckKey == ShotKey && R36Lens != FVector::ZeroVector;
		const FVector HeldLens = R36Lens;
		const FRotator HeldRot = R36Rot;
		FVector H, C, AH, AC;
		float Ht = 180.f, AHt = 180.f;
		if (!Subject || !LGUE3::BodyPoints(Subject, H, C, Ht)) return false;
		const AActor* Other = Subject == Arin ? R36OtherSpeaker.Get() : Arin;
		if (!Other || Other == Subject || !LGUE3::BodyPoints(Other, AH, AC, AHt)) { AH = H + Subject->GetActorForwardVector() * 200.f; }
		// (lying is the head within 55 cm of the body's lowest point, not the actor's root: Arin kneeling by his
		// father has his root low and was framed as lying)
		const FBox SubBox = LGUE3::BodyBox(Subject);
		// (the dying father propped on his hands: filmed as a lying speaker, from his face's side, but near his own
		// eye level: 8 to 30 degrees down, not the 20 to 60 that looked into his crown and shoulder)
		const bool bPropped = !bBoss && ALGEnemy::R37Scenes() && Subject->ActorHasTag(TEXT("LGFatherPropped"));
		const bool bLying = !bBoss && (bPropped || (SubBox.IsValid && H.Z - SubBox.Min.Z < 55.f));
		const bool bKneelArin = !bLying && Subject == Arin && ALGEnemy::R37Scenes() && SubBox.IsValid && H.Z - SubBox.Min.Z < 130.f;
		// the face's own direction (the head bone's), so the lens goes where the face looks, whatever the body does
		FVector Eye = H, Face = Subject->GetActorForwardVector();
		float EyeScale = 1.f;
		const bool bHasFace = LGUE3::EyePoint(Subject, Eye, Face, EyeScale);
		const FVector FaceH = Face.GetSafeNormal2D().IsNearlyZero() ? Subject->GetActorForwardVector().GetSafeNormal2D() : Face.GetSafeNormal2D();
		// the 180-degree line: speaker to listener; the lens stays on one side of it for the whole scene
		const FVector Axis = (AH - H).GetSafeNormal2D();
		const FVector Perp(-Axis.Y, Axis.X, 0.f);
		if (R36Side == 0.f) R36Side = FVector::DotProduct(POV.Location - H, Perp) >= 0.f ? 1.f : -1.f;
		const float Scale = FMath::Clamp(Ht / 180.f, 0.8f, 3.f);
		// (the bodies in the scene, so the lens is never inside the kneeling Arin's fur or the speaker's own arm, and
		// no body stands between it and the eyes)
		TArray<LGUE3::FCapsule> Bodies;
		if (Other && Other != Subject) LGUE3::BodyCapsules(Other, Bodies, false, 1.35f);
		if (Subject != Arin) LGUE3::BodyCapsules(Arin, Bodies, false, 1.35f);
		LGUE3::BodyCapsules(Subject, Bodies, true, 1.2f);
		// (and the other body's whole bounds, 20 cm larger: the kneeling Arin's shoulder fur reaches far past his bones and
		// filled the father's dying shots although the capsules were clear)
		FBox OtherBox(ForceInit);
		if (const AActor* Ob = Other && Other != Subject ? Other : Subject != Arin ? static_cast<const AActor*>(Arin) : nullptr) OtherBox = LGUE3::BodyBox(Ob);
		if (OtherBox.IsValid) OtherBox = OtherBox.ExpandBy(8.f);
		// Arin can still be rising from the killing blow when the release
		// starts. Keep both the close-up and the reverse clear of his reach
		// for the whole shot, independent of his pose on the first frame.
		const ALGDrumback* Mount = ALGDrumback::Find(W);
		const bool bRelease = Mount && Mount->IsLeaving();
		const bool bReserveArin = bRelease && Subject != Arin;
		if (bReserveArin)
		{
			// The last combat pose can leave a transient, oversized weapon
			// box over the good shoulder. Use the standing reservation below
			// and the live bone capsules. Shoot from the open flank even if
			// the preceding camera repair happened to cross the eyeline.
			OtherBox = FBox(ForceInit);
			R36Side = FVector::DotProduct(H - Mount->GetActorLocation(), Perp) >= 0.f ? 1.f : -1.f;
		}
		auto BodiesClear = [&Bodies, &OtherBox, W, bReserveArin, Arin](const FVector& Lens, const FVector& To)
		{
			if (bReserveArin && FMath::PointDistToSegment(Arin->GetActorLocation() * FVector(1, 1, 0),
				FVector(Lens.X, Lens.Y, 0), FVector(To.X, To.Y, 0)) < 108.f) return false;
			for (const LGUE3::FCapsule& Cp : Bodies)
				if (FMath::PointDistToSegment(Lens, Cp.A, Cp.B) < Cp.R + 30.f) return false;
			if (OtherBox.IsValid && (OtherBox.IsInside(Lens) || FMath::LineBoxIntersection(OtherBox, Lens, To, To - Lens))) return false;
			if (InBeast(W, Lens, To)) return false;
			return !LGUE3::SegmentBlocked(Lens, To, Bodies, 8.f);
		};
		// the mouth too (an arm across the dying father's chin hid his mouth while he spoke): under the head bone, forward
		FVector Mouth = H;
		if (bHasFace)
		{
			const FVector Up = ((Eye - H) / FMath::Max(0.3f, EyeScale) - Face * 9.f) / 9.f;
			Mouth = H + (Face * 10.f - Up * 4.f) * EyeScale;
		}
		// the vertical half-angle at this aspect against the 1.54 window the close-up was tuned on
		const float HTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 30.f, 50.f)) * 0.5f);
		const float AspectDist = FMath::Clamp((HTan / 1.54f) / FMath::Max(0.05f, HTan / FMath::Max(1.f, Aspect())), 1.f, 1.6f);
		FVector Best = FVector::ZeroVector, Look = H;
		float BestScore = -1e9f;
		// "Arin's boot sits in the corner": the propped father's lens also counts how much of Arin's body (points along
		// his bone capsules) lands inside the frame, and a lens that keeps him out of it wins
		TArray<FVector> ArinPts;
		if (bPropped)
		{
			TArray<LGUE3::FCapsule> AC2;
			LGUE3::BodyCapsules(Arin, AC2, false, 1.f);
			for (const LGUE3::FCapsule& Cp : AC2)
				for (const float K : { 0.f, 0.5f, 1.f }) ArinPts.Add(FMath::Lerp(Cp.A, Cp.B, K));
		}
		const float HHalfTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 30.f, 50.f)) * 0.5f);
		auto InFrameShare = [&ArinPts, HHalfTan, this](const FVector& Lens, const FVector& At)
		{
			if (ArinPts.Num() == 0) return 0.f;
			const FMatrix M = FRotationMatrix((At - Lens).Rotation());
			const FVector F = M.GetUnitAxis(EAxis::X), Rt = M.GetUnitAxis(EAxis::Y), Up = M.GetUnitAxis(EAxis::Z);
			const float VTan = HHalfTan / FMath::Max(1.f, Aspect());
			int32 In = 0;
			for (const FVector& P : ArinPts)
			{
				const FVector D = P - Lens;
				const float Z = FVector::DotProduct(D, F);
				if (Z < 5.f) continue;
				if (FMath::Abs(FVector::DotProduct(D, Rt)) < Z * HHalfTan * 1.05f && FMath::Abs(FVector::DotProduct(D, Up)) < Z * VTan * 1.05f) ++In;
			}
			return static_cast<float>(In) / ArinPts.Num();
		};
		FCloseSetScene SetScene;
		if (!bLying && !bBoss && CVarCloseSet.GetValueOnGameThread() != 0) CloseSetScene(W, ShotKey, H, Arin, Subject, SetScene, Other);
		static const bool bShotLog = FParse::Param(LGLaunch::Line(), TEXT("devCamFrameLog"));
		// (a lying speaker may be filmed from either side of the line, nearer or further: the father's own arm lay
		// across his chin from every lens on our side; the other side scores lower, never wins over a clear one here)
		for (const float SideK : { 1.f, -1.f })
		for (const float Dist : { 150.f, 115.f, 200.f })
		for (const float Off : { 0.f, 20.f, -20.f, 40.f, -40.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f })
		for (const float Lift : { 0.35f, 0.9f, 1.6f, 3.f })
		{
			if (!bLying && (Lift > 0.5f || SideK < 0.f || Dist != 150.f)) continue;
			const float Side = R36Side * SideK;
			FVector L;
			if (bBoss)
			{
				const FVector Fwd = Subject->GetActorForwardVector().GetSafeNormal2D();
				// (1.1 heights out cut Veyr's helm off the top of the frame: 1.5 out, the helm on the upper third)
				L = C + FRotator(0.f, Off + 15.f * R36Side, 0.f).RotateVector(Fwd) * (Ht * 1.5f + 150.f) * FMath::Min(AspectDist, 1.25f) - FVector(0, 0, Ht * 0.2f); // (further on a 20:9 phone, the helm's spikes were cut)
				Look = H;
			}
			else if (bLying)
			{
				// (the round-36 side view showed the father's crown: the lens now sits where his face looks, halved
				// toward our side of the line and lifted, 1.5 m off: his face and eyes in a three-quarter view)
				// (the lens swept round the face, so a son kneeling in front of it leaves another way in: from above his
				// shoulder line, or past his side)
				const FVector Hz = FRotator(0.f, (30.f + Off) * Side, 0.f).RotateVector(FaceH);
				// (the lens looks down into his face from above Arin's side, as a son kneeling over him sees it: the
				// face's own horizontal direction turned by Off, raised 20 to 60 degrees (Lift 0.35 -> 20, 0.9 -> 35,
				// 1.6 -> 48, 3 -> 60), not along the ground at his ear with his own shoulder blurred across the frame)
				const float Elev = FMath::DegreesToRadians(bPropped ? (Lift < 0.5f ? 8.f : Lift < 1.f ? 16.f : Lift < 2.f ? 24.f : 32.f)
					: Lift < 0.5f ? 20.f : Lift < 1.f ? 35.f : Lift < 2.f ? 48.f : 60.f);
				const FVector Dir = (Hz * FMath::Cos(Elev) + FVector(0, 0, FMath::Sin(Elev))).GetSafeNormal();
				L = Eye + Dir * Dist;
				Look = Eye;
			}
			else
			{
				// the lens in front of the speaker's face, 30 degrees toward our side of the 180-degree line: the
				// face toward the lens even when the speaker looks away from the listener (the father's first line showed
				// his back); the listener's shoulder at the frame's edge when he stands in front of the speaker
				const FVector Dir = FRotator(0.f, (30.f + Off) * R36Side, 0.f).RotateVector(bHasFace ? FaceH : Axis);
				// (160 cm was set on the Mac's 1.54 window; on a 20:9 phone the frame is 30% shorter and the head
				// to chest span filled 102-104% of it, the crown cut: the distance keeps the span at the 1.54 frame's share)
				L = H + Dir * 160.f * Scale * AspectDist - FVector(0, 0, 4.f);
				Look = H - FVector(0, 0, 18.f * Scale); // the eyes on the upper third of a 160 cm medium close-up
				// (Arin kneeling by his propped father bows his head: from head height the lens saw his crown and
				// his own knee. Kneeling, the lens drops 40 cm and looks up into his face)
				if (bKneelArin) { L.Z -= 40.f * Scale; Look = bHasFace ? Eye - FVector(0, 0, 6.f) : H; }
			}
			const bool bClear = !WorldBetween(W, L, H, 0.f, { Arin, Subject }) && !WorldBetween(W, L, L + (L - H).GetSafeNormal() * 30.f, 0.f, { Arin, Subject })
				&& BodiesClear(L, bHasFace ? Eye : H) && (!bHasFace || bLying || BodiesClear(L, Mouth));
			// (a lying speaker's mouth and chin clear too, scored rather than required: the dying father's own
			// forearm lay across his chin in every one of his lines; a clear mouth now outranks a smaller side offset)
			const bool bMouthClear = !bLying || !bHasFace || (BodiesClear(L, Mouth) && BodiesClear(L, Mouth - (Eye - Mouth) * 0.6f));
			// (and the face toward the lens: a lens the face turns from scores under a clear one it faces)
			const float Toward = bHasFace ? FVector::DotProduct(Face, (L - Eye).GetSafeNormal()) : 1.f;
			float Score = bLying ? (bClear ? 10.f : 0.f) + (bClear && bMouthClear ? 6.f : 0.f) + (Toward > 0.3f ? 5.f : 0.f) + Toward * 2.f - FMath::Abs(Off) / 60.f + (Lift > 0.5f && Lift < 2.f ? 1.5f : 0.f)
					- (SideK < 0.f ? 2.f : 0.f) - FMath::Abs(Dist - 150.f) / 100.f // (115 cm put Arin's fur between the lens and the face on the phone, 2 of 10 lines failed; 150 keeps the face clear, his boot at the corner)
				: (bClear ? 10.f : 0.f) + (Toward > 0.3f ? 5.f : 0.f) - FMath::Abs(Off) / 20.f;
			// (LGCore::TwoShot::SetScore): a standing speaker's close-up has the set behind the face, not a wall, and no
			// prop across the frame
			if (!bLying && !bBoss && bClear && CVarCloseSet.GetValueOnGameThread() != 0) Score += CloseSet(W, L, Look, H, Arin, Subject, Aspect(), SetScene, Toward);
			// (and within a line chosen again, the lens it holds keeps the line unless another is clearly better: Arin's yard
			// line jumped between two near-equal lenses on the 0.3 s retries)
			if (!bLying && !bBoss && CVarCloseSet.GetValueOnGameThread() != 0 && GSetRecheckKey == ShotKey && FVector::Dist(L, R36Lens) < 40.f) Score += static_cast<float>(LGCore::TwoShot::SetHold);
			const float ArinIn = bPropped ? InFrameShare(L, Look) : 0.f;
			if (bPropped) Score -= ArinIn * 12.f;
			if (bShotLog && bLying) UE_LOG(LogLastGod, Log, TEXT("CamR36 lying try side %.0f dist %.0f off %.0f lift %.2f: clear %d mouth %d toward %.2f score %.2f"), SideK, Dist, Off, Lift, bClear ? 1 : 0, bMouthClear ? 1 : 0, Toward, Score);
			if (Score > BestScore) { BestScore = Score; Best = L; }
		}
		// (the lens often missed the speaker, and Arin faced another way): a
		// standing speaker with a listener in the scene is filmed over the listener's shoulder, on our side of the 180-degree
		// line: the speaker's face toward the lens, the listener's head and shoulder at the near edge of the frame. Lines that
		// pass between the two cut shot / reverse shot, the lens staying on the same side. The close-up above stays the
		// fallback when no shoulder lens is clear
		bool bOverShoulder = false;
		R36Fov = 0.f;
		R36OtsListener.Reset();
		// (a listener lying on the ground is not filmed over: his head alone at the frame's edge, his body out of
		// it; the two-shot below keeps his chest in the frame too)
		const FBox OtherBox2 = Other && Other != Subject ? LGUE3::BodyBox(Other) : FBox(ForceInit);
		const bool bOtherLying = Other && Other != Subject && (Other->ActorHasTag(TEXT("LGFatherPropped")) || (OtherBox2.IsValid && AH.Z - OtherBox2.Min.Z < 55.f));
		if (!bBoss && !bLying && !(bOtherLying && CVarLineTwoShot.GetValueOnGameThread() != 0) && Other && Other != Subject && ALGEnemy::R36Combat() && LGUE3::SceneFramingOn())
		{
			const float Gap = static_cast<float>(FVector::Dist2D(H, AH));
			if (Gap > 70.f && Gap < 700.f)
			{
				// the listener's own capsules only as obstacles between the lens and the speaker's face (the lens sits by him)
				TArray<LGUE3::FCapsule> Listener;
				LGUE3::BodyCapsules(Other, Listener, false, 1.35f); // (as R36FaceOk judges it)
				TArray<LGUE3::FCapsule> SpeakerArms;
				LGUE3::BodyCapsules(Subject, SpeakerArms, true, 1.2f);
				// the speaker's head-to-chest span, which a longer lens keeps at about 30 % of the frame's height
				float OtsBest = -1e9f, OtsFov = 0.f;
				FVector OtsLens = FVector::ZeroVector, OtsLook = Eye;
				const float Span = FMath::Max(30.f, static_cast<float>(FVector::Dist(H + FVector(0, 0, 14.f), C)));
				// (the side offsets wide enough that the line to the speaker's eyes passes outside the listener's fur and
				// arms: at 50-80 cm it crossed his shoulder box on every line of the dawn scene)
				// (of the gate: the listener's head has to sit inside the 40-50 degree lens, so the lens stands well
				// behind him, 1.5 to 3 m, and 0.6 to 1.4 m to the side: at 0.5-1.1 m back his head was 70 degrees off the axis)
				for (const float Back : { 150.f, 200.f, 260.f, 320.f })
				for (const float SideOff : { 60.f, 85.f, 110.f, 140.f })
				for (const float Up : { 15.f, 35.f })
				{
					const FVector L = AH + Axis * Back * Scale + Perp * R36Side * SideOff * Scale + FVector(0.f, 0.f, Up * Scale);
					// aim a little toward the listener so both heads sit in the frame (the speaker on the far third)
					const FVector At = FMath::Lerp(Eye, AH, 0.22f) - FVector(0.f, 0.f, 6.f * Scale);
					const FRotator Rot = (At - L).Rotation();
					// (the horizontal FOV that puts the span at 30 % of the frame's height at the speaker's distance)
					const float VTanW = Span / (2.f * 0.3f * FMath::Max(50.f, static_cast<float>(FVector::Dist(L, Eye))));
					const float Fov = FMath::Clamp(FMath::RadiansToDegrees(2.f * FMath::Atan(VTanW * Aspect())), 18.f, 50.f);
					FVector2D Ps, Pl;
					const bool bSp = LGUE3::Project(Eye, L, Rot, Fov, Aspect(), Ps);
					const bool bLi = LGUE3::Project(AH, L, Rot, Fov, Aspect(), Pl);
					if (!bSp || !bLi) continue;
					const bool bSpIn = FMath::Abs(Ps.X) < 0.7f && FMath::Abs(Ps.Y) < 0.75f;
					const bool bLiIn = FMath::Abs(Pl.X) < 1.1f && FMath::Abs(Pl.Y) < 1.0f; // (his head and shoulder at the edge)
					if (!bSpIn || !bLiIn) continue;
					// "the foreground head is a blown-out blob covering 40 % of the frame": the listener's head at most
					// 30 % of the frame's height, and kept toward the edge, not across the middle
					const float VTanF = FMath::Tan(FMath::DegreesToRadians(Fov) * 0.5f) / FMath::Max(1.f, Aspect());
					const float LiHead = 30.f * Scale / (2.f * VTanF * FMath::Max(30.f, static_cast<float>(FVector::Dist(L, AH))));
					if (LiHead > 0.3f || FMath::Abs(Pl.X) < 0.55f) continue;
					// the speaker's eyes clear of the listener, the world and the speaker's own arms
					if (LGUE3::SegmentBlocked(L, Eye, Listener, 4.f) || WorldBetween(W, L, Eye, 0.f, { Arin, Subject, Other })) continue;
					if (bRelease && !BodiesClear(L, Eye)) continue;
					// (and on the listener's side of any wall: the lens stands up to 3 m behind him)
					if (WorldBetween(W, AH, L, 12.f, { Arin, Subject, Other })) continue;
					// (and clear of the speaker's own arms: a hand raised to the chin)
					if (LGUE3::SegmentBlocked(L, Eye, SpeakerArms, 4.f)) continue;
					bool bInBody = false;
					for (const LGUE3::FCapsule& Cp : Listener) if (FMath::PointDistToSegment(L, Cp.A, Cp.B) < Cp.R + 12.f) { bInBody = true; break; }
					if (bInBody) continue;
					const float Toward = bHasFace ? FVector::DotProduct(Face, (L - Eye).GetSafeNormal()) : 0.5f;
					if (Toward < 0.15f) continue;
					// the speaker off centre on the far side, the listener's head near the frame edge, a face that looks at us
					const float Score = Toward * 4.f - FMath::Abs(FMath::Abs(Ps.X) - 0.3f) * 3.f - FMath::Abs(FMath::Abs(Pl.X) - 0.8f) * 2.f - FMath::Abs(Back - 200.f) / 150.f - SideOff / 300.f;
					if (Score > OtsBest) { OtsBest = Score; OtsLens = L; OtsLook = At; OtsFov = Fov; }
				}
				if (OtsBest > -1e8f) { Best = OtsLens; Look = OtsLook; bOverShoulder = true; R36Fov = OtsFov; }
				R36OtsListener = bOverShoulder ? Other : nullptr;
			}
		}
		// (the scene audit): a spoken line with a listener in the scene that the shoulder lens did not take (a
		// speaker or listener lying, a boss, the two further apart than it reaches, no clear shoulder lens) is a two-shot,
		// both in the frame (LGCore::TwoShot); the solo shots above stay only when nobody else is in the line, or no lens
		// holds the two at the size the face check needs
		bool bTwoShot = false;
		FRotator TwoRot = FRotator::ZeroRotator;
		if (!bReaction && !bOverShoulder && Other && Other != Subject && CVarLineTwoShot.GetValueOnGameThread() != 0 && LGUE3::SceneFramingOn())
		{
			FVector TwoLens;
			float TwoFov = 0.f;
			if (R36TwoShot(Arin, Subject, Other, TwoLens, TwoRot, TwoFov)) { Best = TwoLens; R36Fov = TwoFov; bTwoShot = true; R36TwoOther = Other; R36TwoCheck = FMath::Max(R36TwoCheck, 0.2f); R36TwoRetries = 0; }
			else if (ShotKey != R36TwoRetryKey) { R36TwoRetryKey = ShotKey; R36TwoRetries = LGCore::TwoShot::TwoRetries; R36TwoRetry = static_cast<float>(LGCore::TwoShot::TwoRetryWait(R36TwoRetries)); }
		}
		bR36TwoShot = bTwoShot;
		if (!bTwoShot && GSetRecheckKey != ShotKey) { GSetRecheckKey = ShotKey; GSetRechecks = 3; GSetRecheckAt = FPlatformTime::Seconds() + 0.4; }
		R36ShotText = ShotKey;
		R36Lens = Best;
		FRotator R = bTwoShot ? TwoRot : (Look - Best).Rotation();
		if (bBoss && !bTwoShot)
		{
			// the head a third of the way down the letterboxed frame: the view tilted under the line to the head by a third
			// of the half height (at the scene's FOV, about 37 degrees, on a 20:9 screen)
			const float VHalf = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 30.f, 50.f)) * 0.5f) / FMath::Max(1.f, Aspect())));
			R.Pitch -= VHalf * 0.33f;
		}
		if (bPropped && !bTwoShot)
		{
			// his eyes on the upper third: the view tilted under the line to his eyes by a quarter of the half height
			const float VHalf = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 30.f, 50.f)) * 0.5f) / FMath::Max(1.f, Aspect())));
			R.Pitch -= VHalf * 0.3f;
			UE_LOG(LogLastGod, Log, TEXT("CamR37: propped father lens, Arin in frame %.0f%%"), InFrameShare(Best, Look) * 100.f);
		}
		// (a two-shot's tilt is its own: LGCore::TwoShot::PitchMin .. PitchMax, down far enough to see a body on the ground)
		if (!bTwoShot) R.Pitch = FMath::Clamp(R.Pitch, bBoss ? 0.f : bLying ? -70.f : bOverShoulder ? -20.f : -12.f, bBoss ? 20.f : bKneelArin ? 18.f : bOverShoulder ? 15.f : 8.f);
		R.Roll = 0.f;
		// (the scene gate: Mardun's "Mine. That's mine." had his head above the frame): a boss whose head leaves the
		// letterbox is filmed from further back, up to twice as far, until it fits (Mardun, the later bosses framed on
		// the chest with the head cut off at the top: the crown, not the head bone, has to fit, and a standing
		// speaker's close-up is checked the same way)
		const FVector Crown = H + FVector(0.f, 0.f, 16.f * FMath::Clamp(Ht / 180.f, 0.8f, 3.f));
		if (!bTwoShot && (bBoss || (!bLying && !bOverShoulder && !bKneelArin)))
			for (int32 Step = 0; Step < 5; ++Step)
			{
				FVector2D HS, CS;
				const float F = FMath::Clamp(POV.FOV, 30.f, 50.f);
				if (!LGUE3::Project(H, Best, R, F, Aspect(), HS) || !LGUE3::Project(Crown, Best, R, F, Aspect(), CS)
					|| (FMath::Abs(HS.Y) < 0.8f && FMath::Abs(HS.X) < 0.85f && CS.Y < 0.88f)) break;
				const FVector Pulled = Best - R.Vector() * (Ht * 0.25f + 40.f);
				if (WorldBetween(W, Best, Pulled, 10.f, { Arin, Subject })) break;
				Best = Pulled;
			}
		// (a lens once chosen holds for the whole line): a solo close-up chosen again within its line
		// keeps the lens and the aim it holds when the new lens is the same one moved a little (the 0.3 s retries re-aimed
		// at the moving head, 2-4 degree hops 0.4 and 0.7 s into the old woman's line); only another lens (a prop over the
		// frame, LGCore::TwoShot::SetPropRecut) cuts
		if (bSameLine && !bTwoShot && !bLying && !bBoss && CVarCloseSet.GetValueOnGameThread() != 0 && FVector::Dist(Best, HeldLens) < static_cast<float>(LGCore::TwoShot::LineLockCm))
		{
			Best = HeldLens;
			R = HeldRot;
		}
		R36Lens = Best;
		R36Rot = R;
		UE_LOG(LogLastGod, Log, TEXT("CamR36: %s %s shot from %s (pitch %.1f, side %.0f)"), *Subject->GetName(), bReaction ? TEXT("reaction") : bTwoShot ? TEXT("two-shot") : bBoss ? TEXT("boss low-angle") : bLying ? TEXT("lying profile") : bOverShoulder ? TEXT("over-the-shoulder") : TEXT("speaker close-up"), *Best.ToCompactString(), R.Pitch, R36Side);
	}
	POV.Location = R36Lens;
	POV.Rotation = R36Rot;
	POV.FOV = R36Fov > 0.f ? R36Fov : FMath::Clamp(POV.FOV, 30.f, 50.f);
	FVector KH, KC;
	float KHt = 180.f;
	if (Subject && LGUE3::BodyPoints(Subject, KH, KC, KHt)) KeyLight(Subject, KH, POV, Dt);
	// (the sequence's depth of field kept the focus of its own keyed lens, metres off, and blurred the face; the
	// focus now sits on the subject's eyes from the grammar's lens, at f/4 at least so the whole face is sharp)
	if (Subject)
	{
		FVector E, Fc;
		float Sc = 1.f;
		if (!LGUE3::EyePoint(Subject, E, Fc, Sc)) E = KH;
		FPostProcessSettings& PP = POV.PostProcessSettings;
		PP.bOverride_DepthOfFieldFocalDistance = true;
		PP.DepthOfFieldFocalDistance = FMath::Max(10.f, static_cast<float>(FVector::Dist(POV.Location, E)));
		PP.bOverride_DepthOfFieldFstop = true;
		// (a two-shot keeps the listener sharp too: f/8 at least)
		PP.DepthOfFieldFstop = FMath::Max(bR36TwoShot ? 8.f : 4.f, PP.DepthOfFieldFstop);
		POV.PostProcessBlendWeight = FMath::Max(POV.PostProcessBlendWeight, 1.f);
	}
	bR6FixFrame = true;
	return true;
}

bool ULGCameraGuard::R37NarrationShot(ALGCharacter* Arin, const FString& Text, FMinimalViewInfo& POV)
{
	FVector H, C;
	float Ht = 180.f;
	if (!LGUE3::BodyPoints(Arin, H, C, Ht)) return false;
	if (R37NarrText != Text) { R37NarrText = Text; R37NarrOn = false; R37NarrLogged = false; }
	// (checked every frame until it trips: the sequence cuts to the close view mid-line)
	if (!R37NarrOn)
	{
		// the keyed view: near Arin, and his head not inside the frame
		const FMatrix M = FRotationMatrix(POV.Rotation);
		const FVector F = M.GetUnitAxis(EAxis::X), Rt = M.GetUnitAxis(EAxis::Y), Up = M.GetUnitAxis(EAxis::Z);
		const float HTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 10.f, 120.f)) * 0.5f), VTan = HTan / FMath::Max(1.f, Aspect());
		const FVector D = H - POV.Location;
		const float Z = FVector::DotProduct(D, F);
		const bool bHeadIn = Z > 10.f && FMath::Abs(FVector::DotProduct(D, Rt)) < Z * HTan && FMath::Abs(FVector::DotProduct(D, Up)) < Z * VTan * 0.92f;
		const float Near = FMath::Min(FVector::Dist(POV.Location, H), FVector::Dist(POV.Location, C));
		if (Near > 250.f || bHeadIn)
		{
			if (!R37NarrLogged) UE_LOG(LogLastGod, Log, TEXT("CamR37: narration '%s' keyed view kept so far (%.0f cm off Arin, head in frame %d)"), *Text.Left(28), Near, bHeadIn ? 1 : 0);
			R37NarrLogged = true;
			return false;
		}
		UWorld* W = Arin->GetWorld();
		const FVector Fwd = Arin->GetActorForwardVector().GetSafeNormal2D();
		float BestScore = -1e9f;
		for (const float Off : { 35.f, -35.f, 55.f, -55.f, 15.f, -15.f, 80.f, -80.f })
		for (const float Dist : { 320.f, 260.f, 400.f })
		{
			const FVector L = C + FRotator(0.f, Off, 0.f).RotateVector(Fwd) * Dist * FMath::Clamp(Ht / 180.f, 0.8f, 2.f) + FVector(0, 0, (H.Z - C.Z) * 0.6f);
			const bool bClear = !WorldBetween(W, L, H, 0.f, { Arin }) && !WorldBetween(W, L, C, 0.f, { Arin }) && !WorldBetween(W, L, L + (L - C).GetSafeNormal() * 40.f, 0.f, { Arin });
			const float Score = (bClear ? 10.f : 0.f) - FMath::Abs(FMath::Abs(Off) - 35.f) / 30.f - FMath::Abs(Dist - 320.f) / 200.f;
			if (Score > BestScore) { BestScore = Score; R37NarrLens = L; }
		}
		if (BestScore < 5.f) { R37NarrText = Text; return false; }
		FRotator R = ((C + (H - C) * 0.55f) - R37NarrLens).Rotation();
		R.Roll = 0.f;
		R.Pitch = FMath::Clamp(R.Pitch, -12.f, 8.f);
		R37NarrRot = R;
		R37NarrOn = true;
		UE_LOG(LogLastGod, Log, TEXT("CamR37: narration '%s' over a keyed view %.0f cm off Arin without his head: medium shot from %s"), *Text.Left(28), Near, *R37NarrLens.ToCompactString());
	}
	if (!R37NarrOn) return false;
	POV.Location = R37NarrLens;
	POV.Rotation = R37NarrRot;
	POV.FOV = FMath::Clamp(POV.FOV, 30.f, 50.f);
	FPostProcessSettings& PP = POV.PostProcessSettings;
	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = FMath::Max(10.f, static_cast<float>(FVector::Dist(POV.Location, H)));
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = FMath::Max(4.f, PP.DepthOfFieldFstop);
	POV.PostProcessBlendWeight = FMath::Max(POV.PostProcessBlendWeight, 1.f);
	bR6FixFrame = true;
	return true;
}

static TAutoConsoleVariable<int32> CVarSigHero(TEXT("lg.SigHero"), 1, TEXT("1.0.51 (LGCore/LGSceneLens.h, SK-02): a boss's signature shot looks for a lens with Arin whole beside the boss, not cut by the frame's edge. 0: the boss alone, as before"), ECVF_Default);

static TAutoConsoleVariable<int32> CVarSigFree(TEXT("lg.SigFree"), 1, TEXT("1.0.50 (LGCore/LGSceneLens.h, SigSeen): the signature shot asks a free view of Arin as of the boss, along its whole push-in. 0: one line to his head from its first picture"), ECVF_Default);

bool ULGCameraGuard::R37SignatureShot(ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	const ULGAttackTokenSubsystem* Tok = W->GetSubsystem<ULGAttackTokenSubsystem>();
	ALGEnemy* Boss = nullptr;
	if (Tok)
		for (const TWeakObjectPtr<ALGEnemy>& E : Tok->GetEnemies())
			if (E.IsValid() && E->IsBoss() && E->InSignature()) { Boss = E.Get(); break; }
	if (!Boss) { R37SigBoss.Reset(); return false; }
	FVector H, C;
	float Ht = 300.f;
	if (!LGUE3::BodyPoints(Boss, H, C, Ht)) return false;
	const FBox Box = LGUE3::BodyBox(Boss);
	const float FeetZ = Box.IsValid ? Box.Min.Z : C.Z - Ht * 0.5f;
	// (the body's whole box, horns and crests too: the bones' height cut a later boss's horns and a later boss's halo at the top)
	if (Box.IsValid) Ht = FMath::Max(Ht, static_cast<float>(Box.Max.Z - Box.Min.Z));
	if (R37SigBoss.Get() != Boss)
	{
		R37SigBoss = Boss;
		FVector ToArin = (Arin->GetActorLocation() - C).GetSafeNormal2D();
		if (ToArin.IsNearlyZero()) ToArin = Boss->GetActorForwardVector().GetSafeNormal2D();
		const float HTan = FMath::Tan(FMath::DegreesToRadians(40.f) * 0.5f);
		const float VTan = HTan / FMath::Max(1.f, Aspect());
		// the whole body in 68% of the frame's height at FOV 40 (75% cut a later boss's crest at 20:9)
		const float Dist = FMath::Clamp(Ht * 0.5f / (VTan * 0.68f), 350.f, 3500.f);
		float BestScore = -1e9f;
		// (SK-02: he was cut off by the edge, or play went on from a frame without him: LGCore::SceneLens weighs his place)
		namespace SL = LGCore::SceneLens;
		if (CVarSigHero.GetValueOnGameThread() != 0)
		{
			FVector AH, AC;
			float AHt = 180.f;
			if (!LGUE3::BodyPoints(Arin, AH, AC, AHt)) { AC = Arin->GetActorLocation(); AH = AC + FVector(0.f, 0.f, 80.f); }
			const float ArinDist = static_cast<float>(FVector::Dist2D(AH, C));
			TArray<LGUE3::FCapsule> BossCaps;
			LGUE3::BodyCapsules(Boss, BossCaps);
			SL::FSigPlace Best;
			float BestOff = 0.f, BestReach = 1.f;
			bool bBestArin = false, bBestBoss = false;
			TArray<const UPrimitiveComponent*, TInlineAllocator<24>> SigNear;
			SolidNear(C, Dist * 1.5f + 60.f, SigNear);
			R37SigClear = false;
			for (const float Off : SL::SigOffs)
			for (const float K : SL::SigReach)
			{
				const FVector L = FVector(C.X, C.Y, FeetZ + Ht * 0.28f) + FRotator(0.f, Off, 0.f).RotateVector(ToArin) * Dist * K;
				const bool bClear = !WorldBetween(W, L, H, 0.f, { Arin, Boss }) && !WorldBetween(W, L, C, 0.f, { Arin, Boss }) && !WorldBetween(W, L, L + (L - C).GetSafeNormal() * 60.f, 0.f, { Arin, Boss });
				// (at the end of the push-in the lens stands 12% nearer, below)
				const SL::FSigPlace At = SL::SigPlace(Off, Dist * K, ArinDist, HTan), End = SL::SigPlace(Off, Dist * K * 0.88f, ArinDist, HTan);
				float ArinScore = SL::SigArinScore(At, End, static_cast<float>(FVector::Dist(L, AH)) * 0.88f, LGUE3::SegmentBlocked(L, AH, BossCaps));
				// (only for a lens that could still be the best: these are the dear questions)
				if (SL::SigScore(bClear, ArinScore, Off, K) <= BestScore) continue;
				bool bOverArin = false, bOverBoss = false;
				const FVector Aim(C.X, C.Y, FeetZ + Ht * 0.55f);
				if (CVarSigFree.GetValueOnGameThread() == 0) { if (ArinScore > 0.f && WorldBetween(W, L, AH, 0.f, { Arin, Boss })) ArinScore = 0.f; }
				else for (const float U : SL::SigAlong)
				{
					const FVector Lu = FMath::Lerp(L, Aim, SL::SigPushIn * U);
					bOverArin |= SolidCovers(Arin, SigNear, Lu, AH, AC, SL::SigRoomCm);
					bOverBoss |= SolidCovers(Arin, SigNear, Lu, H, C, SL::SigRoomCm);
				}
				ArinScore = SL::SigSeen(ArinScore, bOverArin, bOverBoss);
				const float Score = SL::SigScore(bClear, ArinScore, Off, K);
				if (Score > BestScore) { BestScore = Score; R37SigLens = L; R37SigClear = bClear; Best = At; BestOff = Off; BestReach = K; bBestArin = !bOverArin; bBestBoss = !bOverBoss; }
			}
			UE_LOG(LogLastGod, Log, TEXT("CamR37: %s signature shot %.0f degrees round, reach %.2f, Arin %.0f cm off him at %.2f of the half width (in the frame %d), clear of scenery all the way in: Arin %d, him %d"), *Boss->GetName(), BestOff, BestReach, ArinDist, Best.X, Best.bInFrame ? 1 : 0, bBestArin ? 1 : 0, bBestBoss ? 1 : 0);
		}
		else
		for (const float Off : { 35.f, -35.f, 55.f, -55.f, 20.f, -20.f, 75.f, -75.f, 0.f })
		for (const float K : { 1.f, 0.8f, 1.25f })
		{
			const FVector L = FVector(C.X, C.Y, FeetZ + Ht * 0.28f) + FRotator(0.f, Off, 0.f).RotateVector(ToArin) * Dist * K;
			const bool bClear = !WorldBetween(W, L, H, 0.f, { Arin, Boss }) && !WorldBetween(W, L, C, 0.f, { Arin, Boss }) && !WorldBetween(W, L, L + (L - C).GetSafeNormal() * 60.f, 0.f, { Arin, Boss });
			const float Score = (bClear ? 10.f : 0.f) - FMath::Abs(FMath::Abs(Off) - 35.f) / 40.f - FMath::Abs(K - 1.f) * 2.f;
			if (Score > BestScore) { BestScore = Score; R37SigLens = L; R37SigClear = Score >= 5.f; }
		}
		UE_LOG(LogLastGod, Log, TEXT("CamR37: %s signature-move shot from %s (%.0f cm out, clear %d)"), *Boss->GetName(), *R37SigLens.ToCompactString(), FVector::Dist2D(R37SigLens, C), R37SigClear ? 1 : 0);
	}
	// (no clear lens anywhere round him: the play camera keeps the move rather than a lens inside the ground or a wall)
	if (!R37SigClear) return false;
	// a slow push-in: 12% closer over the move
	const float T = FMath::Clamp(Boss->SignatureTime() / 3.f, 0.f, 1.f);
	const FVector Aim = FVector(C.X, C.Y, FeetZ + Ht * 0.55f);
	const FVector L = FMath::Lerp(R37SigLens, Aim, LGCore::SceneLens::SigPushIn * FMath::InterpEaseInOut(0.f, 1.f, T, 2.f));
	FRotator R = (Aim - L).Rotation();
	R.Roll = 0.f;
	R.Pitch = FMath::Clamp(R.Pitch, -5.f, 25.f);
	POV.Location = L;
	POV.Rotation = R;
	POV.FOV = 40.f;
#if !UE_BUILD_SHIPPING
	// (QA, -devCamProbe: is Arin hidden by scenery in this picture, and the boss)
	static const bool bProbe = FParse::Param(LGLaunch::Line(), TEXT("devCamProbe"));
	if (FVector QH, QC; bProbe)
	{
		float QHt = 180.f;
		TArray<const UPrimitiveComponent*, TInlineAllocator<24>> Near;
		SolidNear(C, static_cast<float>(FVector::Dist(L, C)) + 60.f, Near);
		if (LGUE3::BodyPoints(Arin, QH, QC, QHt)) UE_LOG(LogLastGod, Log, TEXT("SigProbe t=%.2f arin=%d boss=%d"), Boss->SignatureTime(), SolidCovers(Arin, Near, L, QH, QC, 1.f) ? 1 : 0, SolidCovers(Arin, Near, L, H, C, 1.f) ? 1 : 0);
	}
#endif
	FPostProcessSettings& PP = POV.PostProcessSettings;
	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = FMath::Max(10.f, static_cast<float>(FVector::Dist(L, C)));
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = FMath::Max(5.6f, PP.DepthOfFieldFstop);
	POV.PostProcessBlendWeight = FMath::Max(POV.PostProcessBlendWeight, 1.f);
	bR6FixFrame = true;
	return true;
}

// the over-the-shoulder speaker framing and Arin turning to the speaker (0: 1.0.37's framing, for the scene gate's
// before/after sheets)
static TAutoConsoleVariable<int32> CVarSceneFraming(TEXT("lg.SceneFraming"), 1, TEXT("1: speakers over the listener's shoulder, Arin faces the speaker; 0: 1.0.37's framing"), ECVF_Default);
bool LGUE3::GSceneFramingHeld = false;
bool LGUE3::SceneFramingOn() { return !GSceneFramingHeld && CVarSceneFraming.GetValueOnGameThread() != 0; }
static TAutoConsoleVariable<int32> CVarViewAfter(TEXT("lg.ViewAfter"), 1, TEXT("1.0.51 (LGCore/LGViewAfter.h): after a scene play begins on a cut, the lens at its own distance behind Arin, he and the view turned to the goal, and a line said in play leaves the lens the player's. 0: as 1.0.50"));
bool LGUE3::ViewAfterOn() { return CVarViewAfter.GetValueOnGameThread() != 0; }

// the scene gate's record of one spoken line (-devSceneAudit=<dir>, not in Shipping): a screenshot as the line plays
// and a JSON row with where the speaker and the listener sit in the frame (their head bones projected through the lens:
// the bounding-box check), whether the speaker's face is clear and turned to the lens, and how far Arin faces the
// speaker when he listens. Tools/scene_gate.py judges the rows and builds the contact sheets
void ULGCameraGuard::AuditLine(ALGChapterDirector* D, UWorld* W, const AActor* Sp, const FMinimalViewInfo& V, bool bFaceOk, float Frac, bool bOn, bool bOcc, float Toward)
{
#if !UE_BUILD_SHIPPING
	static FString Dir;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devSceneAudit="), Dir); if (!Dir.IsEmpty()) IFileManager::Get().MakeDirectory(*Dir, true); }
	if (Dir.IsEmpty() || !D || !W) return;
	const FLGLine* L = D->CurrentLine();
	if (!L) return;
	static int32 N = 0;
	++N;
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(W, 0);
	const AActor* Listener = Sp == Arin ? R36OtherSpeaker.Get() : Arin;
	if (!Listener && Sp == Arin && D->GetSceneFocal() != Arin && D->GetSceneFocal() && !D->GetSceneFocal()->IsHidden()) Listener = D->GetSceneFocal();
	auto ScreenOf = [this, &V](const AActor* A, FVector2D& Out)
	{
		FVector H, C;
		float Ht = 180.f;
		return A && LGUE3::BodyPoints(A, H, C, Ht) && LGUE3::Project(H, V.Location, V.Rotation, V.FOV, Aspect(), Out);
	};
	FVector2D SpXY(9.f, 9.f), LiXY(9.f, 9.f);
	const bool bSpProj = ScreenOf(Sp, SpXY);
	const bool bLiProj = ScreenOf(Listener, LiXY);
	const bool bListenerIn = bLiProj && FMath::Abs(LiXY.X) <= 1.f && FMath::Abs(LiXY.Y) <= 1.f;
	// Arin's facing toward the speaker (1 = straight at him), when Arin listens
	float ArinFacing = -2.f;
	if (Arin && Sp && Sp != Arin) ArinFacing = FVector::DotProduct(Arin->GetActorForwardVector().GetSafeNormal2D(), ((Sp->GetActorLocation() - Arin->GetActorLocation()) * FVector(1, 1, 0)).GetSafeNormal());
	// (no one upside down, back to front or badly framed): how upright the speaker and Arin stand
	// (their head over their body along the world's up: 1 standing, 0 lying, below 0 upside down) and the lens's own pitch
	// and roll, for Tools/scene_gate.py's orientation rules
	auto Upright = [](const AActor* A)
	{
		FVector H, C;
		float Ht = 180.f;
		return A && LGUE3::BodyPoints(A, H, C, Ht) && !(H - C).IsNearlyZero() ? static_cast<float>((H - C).GetSafeNormal().Z) : 2.f;
	};
	const float SpUp = Upright(Sp), ArinUp = Upright(Arin);
	const FString Shot = FString::Printf(TEXT("%s/%s_%04d.png"), *Dir, *FPaths::GetBaseFilename(W->GetMapName()), N);
	FScreenshotRequest::RequestScreenshot(Shot, false, false);
	// (and 0.7 s later the same moment as 1.0.37 framed it, for the before sheet: R36FaceLog)
	AuditPending = Shot.Replace(TEXT(".png"), TEXT("_before.png"));
	AuditAge = 0.f;
	auto Esc = [](FString S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	const FString Row = FString::Printf(TEXT("{\"n\":%d,\"map\":\"%s\",\"scene\":\"%s\",\"cutscene\":%s,\"speaker\":\"%s\",\"text\":\"%s\",\"listener\":\"%s\",")
		TEXT("\"face_ok\":%s,\"face_on\":%s,\"face_occluded\":%s,\"face_frac\":%.3f,\"toward\":%.2f,\"speaker_xy\":[%.3f,%.3f],\"speaker_projected\":%s,")
		TEXT("\"listener_xy\":[%.3f,%.3f],\"listener_in\":%s,\"arin_facing\":%.2f,\"arin_moving\":%s,\"aspect\":%.2f,\"shot\":\"%s\",")
		TEXT("\"cam_pitch\":%.1f,\"cam_roll\":%.1f,\"speaker_upright\":%.2f,\"arin_upright\":%.2f}\n"),
		N, *Esc(FPaths::GetBaseFilename(W->GetMapName())), *Esc(D->GetCutName()), D->InCutscene() ? TEXT("true") : TEXT("false"), *Esc(L->Speaker), *Esc(L->Text.Left(80)),
		Listener ? *Esc(Listener->GetName()) : TEXT(""), bFaceOk ? TEXT("true") : TEXT("false"), bOn ? TEXT("true") : TEXT("false"), bOcc ? TEXT("true") : TEXT("false"), Frac, Toward,
		SpXY.X, SpXY.Y, bSpProj ? TEXT("true") : TEXT("false"), LiXY.X, LiXY.Y, bListenerIn ? TEXT("true") : TEXT("false"), ArinFacing,
		Arin && Arin->GetVelocity().Size2D() > 15.f ? TEXT("true") : TEXT("false"), Aspect(), *Esc(FPaths::GetCleanFilename(Shot)),
		V.Rotation.Pitch, V.Rotation.Roll, SpUp, ArinUp);
	FFileHelper::SaveStringToFile(Row, *(Dir / TEXT("lines.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
#else
	(void)D; (void)W; (void)Sp; (void)V; (void)bFaceOk; (void)Frac; (void)bOn; (void)bOcc; (void)Toward;
#endif
}

// (the lens often missed the speaker, and Arin faced another way): a line spoken in play, not in a scene, by someone within 12 m while Arin stands still with no foe within
// 8 m, eases the play camera over Arin's shoulder onto the speaker, both heads in the frame (while Arin speaks, onto
// the one he answers). Any camera drag, a step or a foe coming near hands the view straight back to the player.
// Returns the blend (0: the player's own view)
float ULGCameraGuard::TalkFrame(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV)
{
	UWorld* W = Arin->GetWorld();
	AActor* Sp = nullptr;
	const FLGLine* L = D && !D->InCutscene() && LGUE3::SceneFramingOn() ? D->CurrentLine() : nullptr;
	if (L && !L->Speaker.IsEmpty())
	{
		Sp = LGUE3::SpeakerBody(W, L->Speaker);
		if (Sp && Sp != Arin) TalkOther = Sp;
		if (Sp == Arin) Sp = TalkOther.Get();
		if (L->Text != TalkText) { TalkText = L->Text; TalkSide = 0.f; }
	}
	bool bWant = Sp && Sp != Arin && !Sp->IsHidden() && Arin->GetVelocity().Size2D() < 15.f && W->GetTimeSeconds() - Arin->GetLastManualLook() > 1.5;
	// (parts 12 and 13: each picture after a scene had the lens in his neck, for as long as anybody spoke): while the beat
	// gives him something to do the lens is his own. It frames the two of them only where he can do nothing but listen, not in the
	// first seconds after a scene, and from farther off
	namespace VA = LGCore::ViewAfter;
	const bool bAfter = LGUE3::ViewAfterOn();
	const float BackCm = bAfter ? VA::TalkBackCm : 170.f, SideCm = bAfter ? VA::TalkSideCm : 55.f;
	if (bAfter && bWant) bWant = D && D->OnlyListens() && SincePlay > VA::TalkWaitS;
	FVector AH, AC, SH, SC;
	float AHt = 180.f, SHt = 180.f;
	if (bWant) bWant = LGUE3::BodyPoints(Arin, AH, AC, AHt) && LGUE3::BodyPoints(Sp, SH, SC, SHt) && FVector::Dist2D(AH, SH) > 80.f && FVector::Dist2D(AH, SH) < 1200.f && SHt < 400.f;
	if (bWant && D)
		for (const TWeakObjectPtr<ALGEnemy>& E : D->Alive())
			if (E.IsValid() && E.Get() != Sp && FVector::DistSquared2D(E->GetActorLocation(), Arin->GetActorLocation()) < 800.f * 800.f) { bWant = false; break; }
	// (a hand back is quick, the ease in gentle)
	TalkBlend = FMath::FInterpTo(TalkBlend, bWant ? 1.f : 0.f, Dt, bWant ? 2.5f : 6.f);
	if (!bWant) { if (TalkBlend < 0.02f) TalkBlend = 0.f; if (TalkBlend <= 0.f || !TalkLens.IsSet()) return 0.f; }
	else
	{
		const FVector Axis = ((SH - AH) * FVector(1, 1, 0)).GetSafeNormal();
		const FVector Perp(-Axis.Y, Axis.X, 0.f);
		const float Sc = FMath::Clamp(AHt / 180.f, 0.8f, 1.5f);
		// the side: the one nearer the player's own lens, unless the world blocks it (kept for the whole line)
		if (TalkSide == 0.f) TalkSide = FVector::DotProduct(POV.Location - AH, Perp) >= 0.f ? 1.f : -1.f;
		FVector Lens = AH - Axis * BackCm * Sc + Perp * TalkSide * SideCm * Sc + FVector(0.f, 0.f, 15.f * Sc);
		if (WorldBetween(W, Lens, SH, 0.f, { Arin, Sp }) || WorldBetween(W, AH, Lens, 10.f, { Arin, Sp }))
		{
			const FVector Other = AH - Axis * BackCm * Sc - Perp * TalkSide * SideCm * Sc + FVector(0.f, 0.f, 15.f * Sc);
			if (!WorldBetween(W, Other, SH, 0.f, { Arin, Sp }) && !WorldBetween(W, AH, Other, 10.f, { Arin, Sp })) { TalkSide = -TalkSide; Lens = Other; }
		}
		const FVector At = FMath::Lerp(SH, AH, 0.3f) - FVector(0.f, 0.f, 8.f * Sc);
		TalkLens = FTransform((At - Lens).Rotation(), Lens);
		// (a longer lens: the speaker's head-to-chest span at about 30 % of the frame's height, as a scene's shoulder shot)
		const float Span = FMath::Max(30.f, static_cast<float>(FVector::Dist(SH + FVector(0, 0, 14.f), SC)));
		const float VTanW = Span / (2.f * 0.3f * FMath::Max(50.f, static_cast<float>(FVector::Dist(Lens, SH))));
		TalkFov = FMath::Clamp(FMath::RadiansToDegrees(2.f * FMath::Atan(VTanW * Aspect())), 22.f, 60.f);
	}
	const FTransform& T = TalkLens.GetValue();
	POV.Location = FMath::Lerp(POV.Location, T.GetLocation(), TalkBlend);
	POV.Rotation = FQuat::Slerp(POV.Rotation.Quaternion(), T.GetRotation(), TalkBlend).Rotator();
	POV.Rotation.Roll = 0.f;
	if (TalkFov > 0.f) POV.FOV = FMath::Lerp(POV.FOV, TalkFov, TalkBlend);
	return TalkBlend;
}

// ---------------------------------------------------------------- Arin's head in the air (LGCore::Stage)
// In the air the spring arm's lens follows him in the view the player left (a chain swing holds it while the swing
// is cinematic and the guard stands aside; a jump off a ledge, the Galehook's haul, the glide), and a body high over
// the lens could leave only his legs in the frame. Once his head has left the frame in an airborne moment, the lens
// is drawn back and turned until the head sits at AirHeadWantY, eased in, held until he lands and eased back out.
static TAutoConsoleVariable<int32> CVarAirFrame(TEXT("lg.AirFrame"), 1, TEXT("1.0.49 (LGCore::Stage): in the air the view keeps Arin's head in the frame. 0: the 1.0.48 view (legs only, at times)"));

namespace
{
	bool Airborne(const ALGCharacter* Arin)
	{
		const UCharacterMovementComponent* M = Arin ? Arin->GetCharacterMovement() : nullptr;
		return M && (M->IsFalling() || M->IsFlying());
	}
}

void ULGCameraGuard::AirFrame(ALGCharacter* Arin, ALGChapterDirector* D, float Dt, FMinimalViewInfo& POV)
{
	static float Blend = 0.f;
	static bool bNeed = false;
	(void)D;
	const bool bAir = Airborne(Arin);
	if (bAir) AirFor += Dt;
	else if ((AirFor = FMath::Max(0.f, AirFor - Dt * 4.f)) <= 0.f) bNeed = false;
	FVector Head, Chest;
	float Height = 180.f;
	if (!LGUE3::BodyPoints(Arin, Head, Chest, Height)) return;
	const float TanV = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(POV.FOV, 5.f, 170.f)) * 0.5f) / FMath::Max(0.1f, Aspect());
	FVector2D XY(9.f, 9.f);
	const bool bProj = LGUE3::Project(Head, POV.Location, POV.Rotation, POV.FOV, Aspect(), XY);
	if (CVarAirFrame.GetValueOnGameThread() == 0) { Blend = 0.f; bNeed = false; return; }
	const bool bOutNow = bAir && AirFor > 0.05f && !LGCore::Stage::AirHeadInFrame(bProj, XY.X, XY.Y);
	if (bOutNow) bNeed = true;
	// (with EYE held the player's view stands while his head is in it: the air view steps in only for a frame that
	// has lost it, and lets go as soon as it is back, rather than holding the view down till he lands)
	else if (ULGCameraRig::LookUpOn() && Arin->IsFreeLookHeld()) bNeed = false;
	Blend = FMath::FInterpConstantTo(Blend, bNeed ? 1.f : 0.f, Dt, bNeed ? 4.f : 2.5f);
	// (a head out of the frame this very frame is caught in it, not a quarter second later)
	if (bOutNow) Blend = FMath::Max(Blend, LGCore::Stage::AirCatchBlend);
	if (Blend <= 0.f) return;
	// the lens: the view's own yaw, its pitch kept within a band a body reads in, back from the chest at least 4.2 m
	// (a body's height and a half), the head brought to AirHeadWantY of the frame
	const FVector Mid = Chest + (Head - Chest) * 0.5f;
	const float Yaw = POV.Rotation.Yaw;
	const float Pitch = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(POV.Rotation.Pitch)), -28.f, 8.f);
	const float Dist = FMath::Max(static_cast<float>(FVector::Dist(POV.Location, Mid)), FMath::Max(420.f, Height * 2.2f));
	FRotator Rot(Pitch, Yaw, 0.f);
	FVector Lens = Mid - Rot.Vector() * Dist;
	// (the head to its place: the view turned up or down by what AirTilt measures from this lens)
	FVector2D HXY;
	const bool bHP = LGUE3::Project(Head, Lens, Rot, POV.FOV, Aspect(), HXY);
	Rot.Pitch = FMath::Clamp(Rot.Pitch + LGCore::Stage::AirTilt(bHP, HXY.X, HXY.Y, TanV) * (bHP ? 1.f : 0.f), -40.f, 25.f);
	Lens = Mid - Rot.Vector() * Dist;
	// (in front of whatever stands between the lens and his chest)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGAirLens), false, Arin);
	FHitResult Hit;
	if (Arin->GetWorld()->SweepSingleByChannel(Hit, Mid, Lens, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Q) && !Hit.bStartPenetrating)
	{
		Lens = Mid + (Lens - Mid) * FMath::Max(0.3f, Hit.Time - 0.02f);
		// (turned again from where the lens now stands: aimed from 4.2 m, a lens pulled in to 3 m over him left his
		// head under the frame)
		if (LGUE3::Project(Head, Lens, Rot, POV.FOV, Aspect(), HXY))
			Rot.Pitch = FMath::Clamp(Rot.Pitch + LGCore::Stage::AirTilt(true, HXY.X, HXY.Y, TanV), LGCore::Stage::AirReaimMinPitch, LGCore::Stage::AirReaimMaxPitch);
	}
	const float A = FMath::SmoothStep(0.f, 1.f, Blend);
	POV.Location = FMath::Lerp(POV.Location, Lens, A);
	POV.Rotation = FQuat::Slerp(POV.Rotation.Quaternion(), Rot.Quaternion(), A).Rotator();
	POV.Rotation.Roll = 0.f;
}

void ULGCameraGuard::AuditFinal(const FMinimalViewInfo& V)
{
#if !UE_BUILD_SHIPPING
	APlayerCameraManager* PCM = CameraOwner;
	UWorld* W = PCM ? PCM->GetWorld() : nullptr;
	if (!W) return;
	ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(W, 0));
	const ALGGameMode* Mode = W->GetAuthGameMode<ALGGameMode>();
	ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
	if (!Arin) return;
	// (-devStartAuditAt=<s> samples the scene's start that far in, default 0.05 s; natural play's first frame can land
	// later, inside the first line: a 0.44 s load hitch put the awakening's first sample in Arin's line)
	static const float StartAt = [] { float T = 0.05f; FParse::Value(LGLaunch::Line(), TEXT("devStartAuditAt="), T); return FMath::Max(0.05f, T); }();
	if (D && D->SceneStartUnaudited() && D->GetSceneTime() >= StartAt && !D->IsWalkingIn()) AuditStart(D, W, V);
	if (!LGStoryTour::AirDir().IsEmpty() && PCM->GetViewTarget() == Arin) AuditAir(Arin, W, V, CVarAirFrame.GetValueOnGameThread() != 0);
#else
	(void)V;
#endif
}

void ULGCameraGuard::AuditStart(ALGChapterDirector* D, UWorld* W, const FMinimalViewInfo& V)
{
	D->NoteSceneStartAudited();
#if !UE_BUILD_SHIPPING
	const FString& Dir = LGStoryTour::StartDir();
	if (Dir.IsEmpty()) return;
	static int32 N = 0;
	++N;
	const APawn* Arin = UGameplayStatics::GetPlayerPawn(W, 0);
	AActor* F = D->GetSceneFocal();
	float Off = -1.f;
	FVector2D XY(9.f, 9.f);
	bool bProj = false;
	if (F && Arin)
	{
		const FVector To = F->GetActorLocation() - Arin->GetActorLocation();
		Off = LGCore::Stage::YawOff(Arin->GetActorRotation().Yaw, LGCore::Stage::YawTo(To.X, To.Y));
		FVector H, C;
		float Ht = 180.f;
		bProj = LGUE3::BodyPoints(F, H, C, Ht) && LGUE3::Project(H, V.Location, V.Rotation, V.FOV, Aspect(), XY);
		// (a head over the frame's edge with the chest in it still shows who it is)
		if (!(bProj && LGCore::Stage::InFrame(XY.X, XY.Y, 0.f))) { FVector2D CXY; if (LGUE3::Project(C, V.Location, V.Rotation, V.FOV, Aspect(), CXY) && LGCore::Stage::InFrame(CXY.X, CXY.Y, 0.f)) { XY = CXY; bProj = true; } }
	}
	const bool bIn = bProj && LGCore::Stage::InFrame(XY.X, XY.Y, 0.f);
	const bool bPass = LGCore::Stage::StartPasses(F != nullptr, Off, bIn);
	const FString Map = FPaths::GetBaseFilename(W->GetMapName());
	const FString Shot = FString::Printf(TEXT("%s/start_%s_%03d.png"), *Dir, *Map, N);
	FScreenshotRequest::RequestScreenshot(Shot, false, false);
	auto Esc = [](FString S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	const FString Row = FString::Printf(TEXT("{\"n\":%d,\"map\":\"%s\",\"scene\":\"%s\",\"focal\":\"%s\",\"has_focal\":%s,\"yaw_off\":%.1f,\"focal_xy\":[%.3f,%.3f],\"focal_in\":%s,")
		TEXT("\"pass\":%s,\"staged\":%s,\"tour_yaw\":%.1f,\"view_target_arin\":%s,\"shot\":\"%s\"}\n"),
		N, *Esc(Map), *Esc(D->GetCutName()), *Esc(D->GetSceneFocalName()), F ? TEXT("true") : TEXT("false"), Off, XY.X, XY.Y, bIn ? TEXT("true") : TEXT("false"),
		bPass ? TEXT("true") : TEXT("false"), D->IsStaging() ? TEXT("true") : TEXT("false"), LGStoryTour::LastYaw(),
		W->GetFirstPlayerController() && W->GetFirstPlayerController()->PlayerCameraManager && W->GetFirstPlayerController()->PlayerCameraManager->GetViewTarget() == Arin ? TEXT("true") : TEXT("false"),
		*Esc(FPaths::GetCleanFilename(Shot)));
	FFileHelper::SaveStringToFile(Row, *(Dir / TEXT("starts.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	UE_LOG(LogLastGod, Log, TEXT("SceneStart: %s focal %s, yaw off %.1f, in frame %d: %s"), *D->GetCutName(), *D->GetSceneFocalName(), Off, bIn ? 1 : 0, bPass ? TEXT("PASS") : TEXT("FAIL"));
#endif
}

static TAutoConsoleVariable<int32> CVarLensNear(TEXT("lg.LensNear"), 1, TEXT("1.0.49 (LGCore/LGLensNear.h): in the air no rock, wall or ground within 40 cm of the lens (Glasswater's chain swings). 0: the lens where the arm and the air view leave it, as before"));

bool ULGCameraGuard::KeepOutOfWalls(const ALGCharacter* Arin, FMinimalViewInfo& POV)
{
	// (the 20:9 EYE run: the view easing back from a look-up stood inside the wall behind him on 5 frames, a play frame on
	// 1; the guard's own-view rule had passed it, the wall's skin within its 6 cm ball but the component hidden or the arm's
	// line starting inside it. Last of all, whatever moved it, a lens touching or inside blocking scenery (hidden parts too:
	// the guard shows them again) steps in toward his head, 10 cm at a time, to the first place clear of it)
	UWorld* W = Arin ? Arin->GetWorld() : nullptr;
	if (!W) return false;
	// (LGCore/LGCamSteady.h 14: a see-through prop is not a wall; the guard hides one the lens stands in)
	const FSeeSkip SeeScope(true);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGLensOutOfWalls), true, Arin);
	if (const ALGPlayBounds* PB = ALGPlayBounds::Get(W)) Q.AddIgnoredActor(PB);
	auto Inside = [&](const FVector& L)
	{
		TArray<FOverlapResult> Ov;
		for (const ECollisionChannel Ch : { ECC_Camera, ECC_Visibility })
			if (W->OverlapMultiByChannel(Ov, L, FQuat::Identity, Ch, FCollisionShape::MakeSphere(6.f), Q))
				for (const FOverlapResult& O : Ov)
				{
					const AActor* A = O.GetActor();
					if (O.bBlockingHit && O.GetComponent() && !(A && (A->IsA<APawn>() || A->IsA<ASkeletalMeshActor>())) && !SkipSee(O.GetComponent())) return true;
				}
		return false;
	};
	if (!Inside(POV.Location)) return false;
	FVector Head, Chest;
	float Height = 180.f;
	if (!LGUE3::BodyPoints(Arin, Head, Chest, Height)) return false;
	const FVector To = (Head - POV.Location).GetSafeNormal();
	const float Room = static_cast<float>(FVector::Dist(Head, POV.Location));
	for (float Step = 10.f; Step < Room - 30.f; Step += 10.f)
	{
		const FVector L = POV.Location + To * Step;
		if (Inside(L)) continue;
		POV.Location = L;
		if (++WallFixes % 60 == 1) UE_LOG(LogLastGod, Log, TEXT("CamWall: the lens was inside a wall, moved %.0f cm toward his head (%d frames so far)"), Step, WallFixes);
		return true;
	}
	return false;
}

bool ULGCameraGuard::KeepNearClear(const ALGCharacter* Arin, float Dt, FMinimalViewInfo& POV, bool bSkip)
{
	namespace LN = LGCore::LensNear;
	UWorld* W = Arin ? Arin->GetWorld() : nullptr;
	if (!W) return false;
	const FSeeSkip SeeScope(true);
	const bool bAir = Airborne(Arin);
	const FVector L0 = POV.Location;
	// (the air audit's rows: how near the scenery stood to the lens before this and after it; QA runs only)
	const bool bMeasure = !UE_BUILD_SHIPPING && bAir && !LGStoryTour::AirDir().IsEmpty();
	if (bMeasure) NearBeforeCm = NearAfterCm = LN::Graded([&](float R) { return SceneryWithin(W, L0, R, Arin); });
	auto Off = [&] { NearOff = FVector::ZeroVector; NearHeld = -1; bNearOn = false; return false; };
	if (bSkip || CVarLensNear.GetValueOnGameThread() == 0) return Off();
	if (!bAir && !bNearOn && NearOff.IsNearlyZero(0.5f)) return false;
	FVector Head, Chest;
	float Height = 180.f;
	if (!LGUE3::BodyPoints(Arin, Head, Chest, Height)) return Off();
	const bool bTight = SceneryWithin(W, L0, LN::ClearCm, Arin);
	const bool bTightRel = bNearOn && (bTight || SceneryWithin(W, L0, LN::ClearCm + LN::ReleaseCm, Arin));
	const bool bWasOn = bNearOn;
	bNearOn = LN::Wants(bAir, bNearOn, bTight, bTightRel);
	FVector Want = FVector::ZeroVector;
	if (bNearOn)
	{
		const FRotationMatrix M(POV.Rotation);
		const FVector F = M.GetScaledAxis(EAxis::X), R = M.GetScaledAxis(EAxis::Y), U = M.GetScaledAxis(EAxis::Z);
		const float HeadMin = FMath::Min(static_cast<float>(FVector::Dist(L0, Head)), LN::MinHeadCm) - 1.f;
		auto At = [&](int32 I) { const LN::FMove& Mv = LN::Moves[I]; return F * Mv.F + R * Mv.R + U * Mv.U; };
		// (clear of scenery, reached without passing through any, his head in sight from it, no nearer him than 1.3 m)
		auto Passes = [&](int32 I)
		{
			const FVector C = L0 + At(I);
			return FVector::Dist(C, Head) >= HeadMin && !SceneryWithin(W, C, LN::ClearCm, Arin) && !WorldBetween(W, L0, C, 0.f, { Arin }) && !WorldBetween(W, C, Head, 0.f, { Arin });
		};
		bool Ok[LN::NumMoves] = {};
		// (the move held last frame first, and then only the moves at most half as long; else the shortest that passes)
		if (NearHeld >= 0 && NearHeld < LN::NumMoves && Passes(NearHeld))
		{
			Ok[NearHeld] = true;
			for (int32 I = 0; I < LN::NumMoves && LN::Len(LN::Moves[I]) <= 0.5f * LN::Len(LN::Moves[NearHeld]); ++I) if (Passes(I)) { Ok[I] = true; break; }
		}
		else for (int32 I = 0; I < LN::NumMoves; ++I) if (Passes(I)) { Ok[I] = true; break; }
		NearHeld = LN::Pick(Ok, LN::NumMoves, NearHeld);
		// (none passes: the lens stays as far off as it already was)
		Want = NearHeld >= 0 ? At(NearHeld) : NearOff;
	}
	else NearHeld = -1;
	const bool bIn = !Want.IsNearlyZero(0.5f);
	// (the frame it steps in the lens takes the move at once: eased, the first tenth of a second of each swing still had the
	// cliff at the lens (the Glasswater air run: 2 rows, both a swing's first); a move to another move and the way home ease)
	// (and an eased step that would leave scenery inside the clearance is taken whole, its end clear: the held move or the
	// arm's own place, clear by 55 cm when it lets go. The Glasswater air run r7: a move to another move as the second
	// swing turned to a fall left a rock 25 cm off the lens for a frame)
	FVector Eased = FMath::VInterpTo(NearOff, Want, Dt, bIn ? LN::InSpeed : LN::OutSpeed);
	if ((!bNearOn || NearHeld >= 0) && !Eased.Equals(Want, 0.5f) && SceneryWithin(W, L0 + Eased, LN::ClearCm, Arin)) Eased = Want;
	NearOff = !bWasOn && bNearOn && NearHeld >= 0 ? Want : Eased;
	if (!bIn && NearOff.IsNearlyZero(0.5f)) { NearOff = FVector::ZeroVector; return false; }
	const FVector C = L0 + NearOff;
	// (an eased lens between two clear places can still clip a corner: then this frame stays as it came)
	if (WorldBetween(W, L0, C, 0.f, { Arin }) || LensInWall(W, C, Arin)) return false;
	// (the view turned so his chest keeps its place in the frame)
	const FRotator Was = (Chest - L0).Rotation(), Now = (Chest - C).Rotation();
	POV.Rotation.Pitch += FRotator::NormalizeAxis(Now.Pitch - Was.Pitch);
	POV.Rotation.Yaw += FRotator::NormalizeAxis(Now.Yaw - Was.Yaw);
	POV.Location = C;
	if (++NearFixes % 60 == 1)
		UE_LOG(LogLastGod, Log, TEXT("CamNear: the lens kept off the scenery beside it, moved %.0f cm (%s), %d frames so far"), NearOff.Size(), bAir ? TEXT("in the air") : TEXT("landing"), NearFixes);
	if (bMeasure) NearAfterCm = LN::Graded([&](float Rr) { return SceneryWithin(W, C, Rr, Arin); });
	return true;
}

void ULGCameraGuard::AuditAir(ALGCharacter* Arin, UWorld* W, const FMinimalViewInfo& V, bool bFixed)
{
#if !UE_BUILD_SHIPPING
	const FString& Dir = LGStoryTour::AirDir();
	const bool bAir = Airborne(Arin);
	if (!bAir) { if (AirNext > 0.f) { AirNext = 0.f; ++AirEpisode; } return; }
	// (ten rows a second while he is in the air; a shot at each moment's start and once a second after)
	if (Clock < AirNext) return;
	const bool bFirst = AirNext <= 0.f;
	AirNext = Clock + 0.1f;
	static float NextShot = 0.f;
	FVector Head, Chest;
	float Height = 180.f;
	if (!LGUE3::BodyPoints(Arin, Head, Chest, Height)) return;
	FVector2D XY(9.f, 9.f), CXY(9.f, 9.f);
	const bool bProj = LGUE3::Project(Head, V.Location, V.Rotation, V.FOV, Aspect(), XY);
	const bool bCProj = LGUE3::Project(Chest, V.Location, V.Rotation, V.FOV, Aspect(), CXY);
	const bool bIn = LGCore::Stage::AirHeadInFrame(bProj, XY.X, XY.Y);
	const UCharacterMovementComponent* M = Arin->GetCharacterMovement();
	const TCHAR* State = Arin->IsCinematic() ? TEXT("swing") : (M && M->IsFlying() ? TEXT("flying") : TEXT("falling"));
	FString Shot;
	if (bFirst || Clock >= NextShot || (!bIn && AirShots < 400))
	{
		NextShot = Clock + 1.f;
		Shot = FString::Printf(TEXT("%s/air_%03d_%04d.png"), *Dir, AirEpisode, ++AirShots);
		FScreenshotRequest::RequestScreenshot(Shot, false, false);
	}
	const FString Row = FString::Printf(TEXT("{\"episode\":%d,\"t\":%.2f,\"state\":\"%s\",\"head_xy\":[%.3f,%.3f],\"head_projected\":%s,\"head_in\":%s,\"chest_xy\":[%.3f,%.3f],\"chest_projected\":%s,")
		TEXT("\"lens_cm\":%.0f,\"pitch\":%.1f,\"air_frame\":%s,\"near_cm\":%.0f,\"near_before_cm\":%.0f,\"lens_near\":%d,\"map\":\"%s\",\"shot\":\"%s\"}\n"),
		AirEpisode, Clock, State, XY.X, XY.Y, bProj ? TEXT("true") : TEXT("false"), bIn ? TEXT("true") : TEXT("false"), CXY.X, CXY.Y, bCProj ? TEXT("true") : TEXT("false"),
		FVector::Dist(V.Location, Chest), FRotator::NormalizeAxis(V.Rotation.Pitch), bFixed ? TEXT("true") : TEXT("false"),
		NearAfterCm, NearBeforeCm, CVarLensNear.GetValueOnGameThread(),
		*FPaths::GetBaseFilename(W->GetMapName()), *FPaths::GetCleanFilename(Shot));
	FFileHelper::SaveStringToFile(Row, *(Dir / TEXT("air.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
#else
	(void)Arin; (void)W; (void)V; (void)bFixed;
#endif
}
