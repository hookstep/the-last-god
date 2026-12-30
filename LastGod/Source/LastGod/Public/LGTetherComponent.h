// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The Cinder Tethers: two ember brands on chains forged from the shackles of the seven gods. This component draws
// them: a Verlet chain of instanced links from each hand socket to the brand head the move path puts in the world (the
// same point the combo's hit sweep uses, so what you see is what connects), the brand itself, and a burning ribbon
// trail behind each head (procedural mesh, plus a Niagara ember system when one is assigned). It also moves bodies for
// the Tether Pull: haul a foe in (Yank) or zip Arin to it (Zip).
// v12 (one look for both games): the Cinder Brand gripped in each fist (the blade down
// and forward, its edge forward), the chain wound 3.5 turns round the forearm into an iron cuff below the elbow; on a
// throw the coil pays out to 1.5 turns and the brand rides the move path, its edge toward where it flies; heat H per
// brand (0.35 carried, 0.7 winding up, 1 out, 1.6 in Ash Fury) drives the edge gradient, the vent, the last 1.2 m of
// chain and a warm light that only burns while it is out.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LGCore/LGBladeSkin.h"
#include "LGTetherComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UNiagaraComponent;
class UDirectionalLightComponent;
class UNiagaraSystem;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USkeletalMeshComponent;

// (LGCore/LGForge.h, played by LGForgeRuntime.cpp): what the scene in which they are made of his father's sword asks of the chains
// and the blades. As it stands here: nothing, they are as ever
struct FLGForgeHands
{
	bool bGlows = false;       // the blades' heat and colour are told (Heat, Red, Own), not the fight's
	bool bWoundAway = false;   // no chain is wound round his forearms yet
	bool bCuffsAway = false;   // nor the cuffs
	bool bBladesAway = false;  // the blades' places are kept, and another mesh is seen there
	bool bCarry = false;       // still in the scene, his arms already come to where they carry the blades in play
	float Turn = 1.f;          // a blade in his fist: 0 along his knuckles as a clip holds it, 1 as play carries it
	float Heat = 0.35f, Red = 0.f, Own = 1.f;
	float Lamp[2] = { 0.f, 0.f }; // a warm lamp at each fist, candela (0: as ever), and how far it reaches (cm)
	FVector LampAt[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float LampReach = 260.f;
};

UCLASS(ClassGroup = (LastGod), meta = (BlueprintSpawnableComponent))
class LASTGOD_API ULGTetherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULGTetherComponent();

	// 0 = right brand, 1 = left brand. Out: thrown, with its head at World. Not out: back in the hand.
	void SetHead(int32 Hand, bool bOut, const FVector& World);
	// a chain that holds him to something big (the Drumback's ring), seen from across the yard: its links this much larger and
	// at least this hot all along; 1 and 0 are the chain as ever
	void SetHaul(int32 Hand, float Size = 1.f, float Glow = 0.f);
	// a chain laid over something (the Drumback's rein): drawn along Way (from his fist to the brand's ring) for as long as it is
	// out, the brand lying at its end with its edge along Edge, its flat on what it lies on, its point along Lie (zero: on along the
	// chain). SetHaul, or the chain back in his hand, ends it
	void SetRein(int32 Hand, const TArray<FVector>& Way, const FVector& Edge, const FVector& Lie) { if (Hand >= 0 && Hand < 2 && Way.Num() > 1) { Chains[Hand].Rein = Way; Chains[Hand].ReinEdge = Edge; Chains[Hand].ReinLie = Lie; } }
	// v12: the hand is winding up a throw (its brand heats toward 0.7)
	void SetWindup(int32 Hand, bool bOn);
	// A straight hook line to a target for Seconds (Tether Pull / Skyhook flare).
	void HookLine(int32 Hand, AActor* Target, float Seconds);
	// Drag Who to To over Seconds (sweeping, so walls stop it).
	void Yank(AActor* Who, const FVector& To, float Seconds);
	bool IsYanking(const AActor* Who) const;
	// 1 = normal, Ash Fury 1.6: hotter brands and chains, a wider trail.
	void SetHeat(float InHeat) { Heat = InHeat; }
	// (lg.Fire): the brands carry flames of their own: while Fury lasts and through a heavy blow
	void SetAblaze(bool bInAblaze) { bAblaze = bInAblaze; }
	// v12: a brand struck a foe here: a burst of 20 sparks
	void BrandHit(const FVector& At);
	// (Chapter IV, the way up onto the drake): his hands follow the clip, whatever the brands were doing. ClipHands: each
	// brand lies along its own fist's knuckles as the clip holds it and no wrist is turned to a carried line. HoldHead: a brand
	// held at a place in the world (thrown, then bitten in the iron) however the combo sets it each tick; taut, its chain is one
	// straight line from his fist, through Via (the other fist, where that holds the chain too), to the brand. Stow: the brand
	// on his back, crossed with the other, so the hand is free for the iron (it goes there and comes back, it never vanishes).
	// PlaceNow: everything on his hands and arms drawn again where his body stands now (the way up moves him after this tick)
	void SetClipHands(bool bOn) { bClipHands = bOn; }
	bool HasClipHands() const { return bClipHands; }
	void HoldHead(int32 Hand, bool bOn, const FVector& World = FVector::ZeroVector, bool bTaut = false, const FVector& Via = FVector::ZeroVector);
	void SetStowed(int32 Hand, bool bOn) { if (Hand >= 0 && Hand < 2) bStowWanted[Hand] = bOn; }
	float StowedNow(int32 Hand) const { return Hand >= 0 && Hand < 2 ? StowNow[Hand] : 0.f; }
	void PlaceNow();
	// (where that hand closes: the chain leaves the right fist there and runs through the left one)
	FVector FistAt(int32 Hand) const { return HandLocation(Hand); }
	// Show or hide the chains (the father's sword before the awakening).
	void SetTethersVisible(bool bInVisible);
	// with the chains away a scene has put something into this hand (0 right, 1 left: his father's sword), and it closes round it
	void SetSceneFist(int32 Hand, bool bOn) { if (Hand >= 0 && Hand < 2) bSceneFist[Hand] = bOn; }
	// ---- the chains are being made (LGForgeRuntime.cpp)
	void SetForge(const FLGForgeHands& In);
	// his fist, and the chain wound round his forearm, as they are drawn in this frame (their places also while they are not seen); the
	// middle of what a fist holds; false: the body has no such hand
	bool FistDrawn(int32 Hand, FTransform& Out, FVector& Grip) const;
	bool WoundDrawn(int32 Hand, FTransform& Out) const;
	// called in this component's tick: when his fists stand where this frame draws them and before the chains and blades are placed; and
	// when everything stands
	TFunction<void()> HandsPlaced, AfterPlaced;
	// QA (-devShotsBlades): per hand, whether it is out, its heat, how many thrown links there are and how many
	// glow (emissive over 0.3: now, and by round 4's rule), and where the brand's blade middle is
	FString DescribeForQA() const;
	FVector BrandCentre(int32 Hand) const;
	bool IsOut(int32 Hand) const { return Hand >= 0 && Hand < 2 && Chains[Hand].bOut; }

	// ---- (blade spec v2) ----
	// the hero's standing height H (cm) and the hero frame: origin on the ground under the pelvis, forward, out (right)
	float HeroHeight() const { return HeroH; }
	bool HeroFrame(FVector& Origin, FVector& Fwd, FVector& Right) const;
	// the grip centre (the middle of the brand's grip, inside the fist) and the elbow, as drawn
	FVector GripCentre(int32 Hand) const { return Hand >= 0 && Hand < 2 ? GripAt[Hand] : FVector::ZeroVector; }
	// the drawn chain (from the hand to the brand) and the brand's transform
	void ChainPoints(int32 Hand, TArray<FVector>& Out) const;
	FTransform BrandTransform(int32 Hand) const;
	FVector BrandTip(int32 Hand) const;
	// a brand on a spin path (the Ember Cyclone): the play lens rises out of the spin circle
	bool IsSpinning() const { return bSpin[0] || bSpin[1]; }
	FVector BrandFlatNormal(int32 Hand) const { return Hand >= 0 && Hand < 2 && Brands[Hand] ? Brands[Hand]->GetComponentQuat().RotateVector(BrandFlat) : FVector::UpVector; }
	// capture masks: the custom-depth stencil per part (1 body, 2 edge and vent, 3 chain, 4 glove, 5 sparks), the edge
	// and vent drawn by a clone with the body clipped
	void SetMaskMode(bool bOn);
	// live hit sparks and floating embers (QA), and the seconds since the last brand hit
	int32 LiveSparks() const { return Sparks.Num(); }
	void ClearSparks() { Sparks.Reset(); } // (a hard cut: what the last blow struck is not where the next picture is)
	int32 LiveStreakSparks() const;
	double LastHitTime() const { return LastHitAt; }
	FVector LastHitPoint() const { return LastHitPos; }
	// the guard's "Brands High" grip (QA reads it)
	bool IsGuardPose() const { return GuardW > 0.5f; }

	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UStaticMesh> LinkMesh;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UStaticMesh> BrandMesh;
	// v12: the iron cuff below each elbow the coiled chain disappears into
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UStaticMesh> CuffMesh;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UMaterialInterface> ChainMaterial;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UMaterialInterface> BrandMaterial;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UMaterialInterface> TrailMaterial;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UMaterialInterface> FanMaterial;
	// the swept fan's depth along the chain (cm)
	UPROPERTY(EditAnywhere, Category = "Tethers") float FanLength = 190.f;
	// the fan read as a hard-edged card in loop 8 (three scorers): off unless a look pass brings it back
	UPROPERTY(EditAnywhere, Category = "Tethers") bool bFan = false;
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UNiagaraSystem> EmberTrailSystem;
	// v12: the burst where a brand strikes
	UPROPERTY(EditAnywhere, Category = "Tethers") TObjectPtr<UNiagaraSystem> HitSparksSystem;
	UPROPERTY(EditAnywhere, Category = "Tethers") FName HandSockets[2]; // hand_r, hand_l (Manny / Quinn)
	// v12: the forearm the chain winds round runs from these bones (the elbow) to the hand sockets (the wrist)
	UPROPERTY(EditAnywhere, Category = "Tethers") FName LowerArmBones[2]; // lowerarm_r, lowerarm_l
	UPROPERTY(EditAnywhere, Category = "Tethers") int32 Nodes = 20;
	UPROPERTY(EditAnywhere, Category = "Tethers") float LinkRadius = 2.2f;
	// forged links: one SM_ChainLink every LinkPitch cm along the Verlet curve, each turned 90 degrees from the last
	// (v12: the 11.0 x 6.6 cm link at true size, 7.4 cm apart: 13.5 links a metre)
	UPROPERTY(EditAnywhere, Category = "Tethers") float LinkPitch = 7.4f;
	UPROPERTY(EditAnywhere, Category = "Tethers") float LinkScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Tethers") int32 MaxLinks = 200;
	// v12 carry: the coil's turns round the forearm in the hand and while a brand is out
	UPROPERTY(EditAnywhere, Category = "Tethers") float CoilTurns = 3.5f;
	UPROPERTY(EditAnywhere, Category = "Tethers") float CoilTurnsOut = 1.5f;
	// v12: the warm light on a thrown brand (cd); off in the hand
	UPROPERTY(EditAnywhere, Category = "Tethers") float LightCandelas = 30.f;
	UPROPERTY(EditAnywhere, Category = "Tethers") float TrailLife = 0.26f;
	// the trail ribbon's width at the brand (cm), tapering behind it; Ash Fury widens it 1.3 times
	UPROPERTY(EditAnywhere, Category = "Tethers") float TrailWidth = 45.f;
	// the trail never runs longer than this behind the brand (cm): a 7 m whip seen from behind drew a screen-wide bar
	UPROPERTY(EditAnywhere, Category = "Tethers") float TrailMaxLength = 420.f;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	// Sweep: how sideways the brand moved into this sample (0 = straight out or back along the chain, 1 = across it);
	// the ribbon thins to nothing where the brand only flies out or reels in, so a throw leaves no straight bar
	struct FTrailSample { FVector Tip, Root; float Age; FVector Fan = FVector::ZeroVector; float Sweep = 1.f; };
	struct FChain
	{
		bool bOut = false, bWind = false;
		float Size = 1.f, LeastGlow = 0.f; // SetHaul
		TArray<FVector> Rein; FVector ReinEdge = FVector::RightVector, ReinLie = FVector::ZeroVector; // SetRein
		FVector Head = FVector::ZeroVector;
		// the head's velocity (cm/s, smoothed): the drawn links trail it in a whip's bow
		FVector HeadVel = FVector::ZeroVector, LastHead = FVector::ZeroVector;
		// v12: which way the thrown brand's edge faces (smoothed): along its flight, up on a thrust
		FVector EdgeDir = FVector::UpVector;
		TArray<FVector> Pos, Prev;
		TArray<FTrailSample> Trail;
		TWeakObjectPtr<AActor> HookTarget;
		float HookLeft = 0.f;
		// seconds since the chain left the hand (the whip wave runs down it and dies out)
		float OutTime = 0.f;
		// v12: the brand's heat (smoothed) and the coil's turns round the forearm (animated)
		float H = 0.35f, Turns = 3.5f;
	};
	struct FYank { TWeakObjectPtr<AActor> Who; FVector To; float Left; };

	USkeletalMeshComponent* Body() const;
	FVector HandLocation(int32 Hand) const;
	// the wrist (hand socket) and the elbow (lower arm bone), false without the bones
	bool Forearm(int32 Hand, FVector& Wrist, FVector& Elbow) const;
	void StepChain(FChain& C, const FVector& Hand, float Dt);
	void DrawChain(int32 Hand, FChain& C, const FVector& HandPos);
	// the coil round the forearm: links appended to Xf (heat in Hot); returns how many
	int32 AddCoil(int32 Hand, const FChain& C, TArray<FTransform>& Xf, TArray<float>& Hot, int32 Budget);
	void PlaceBrand(int32 Hand, FChain& C);
	void DrawTrail(int32 Hand, FChain& C, float Dt);

	FChain Chains[2];
	bool bClipHands = false, bStowWanted[2] = { false, false }, bHeld[2] = { false, false }, bHeldTaut[2] = { false, false };
	float StowNow[2] = { 0.f, 0.f };
	FVector HeldAt[2] = { FVector::ZeroVector, FVector::ZeroVector }, HeldVia[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FTransform StowXf(int32 Hand) const;
	TArray<FYank> Yanks;
	float Heat = 1.f, DebugClock = 0.f;
	float HandDebugClock = 0.f;
	bool bVisible = true;
	bool bSceneFist[2] = { false, false };
	FLGForgeHands Forge;
	// the imported meshes' own axes: the link's long axis and its flat normal, the brand's ring-to-tip axis, its flat
	// normal and its cutting edge (v12), the cuff's own axis
	FVector LinkLong = FVector::ForwardVector, LinkFlat = FVector::UpVector, BrandLong = FVector::ForwardVector, BrandFlat = FVector::UpVector,
		BrandEdge = FVector::RightVector, CuffAxis = FVector::ForwardVector;
	bool bCinderBrand = false;
	// (feat/arin-v7): the rebuilt brand, link, cuff and the forearm's wound coil from /Game/Tethers/V2, when they
	// are there (lg.TethersV2 0 = the 1.0.39 meshes). The coil is one mesh, wrap and links: it takes the wrap cylinder's
	// place and the instanced links wound round the forearm are not drawn with it
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CoilMesh;
	bool bBrandV2 = false;

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Links[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Brands[2];
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cuffs[2];
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Lights[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EdgeMids[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> VentMids[2];
	// the brand's body (near-black forged iron) and each chain's iron (its hot end's gain) as instances
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> IronMids[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ChainMids[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CuffMids[2];
	// the blades' own glow is magenta: the rebuilt brand's edge and vent, and the swing
	// trail and fan, which go back to ember only while an ember move (Ember Cyclone, Ember Spike) is under way. A blade
	// skin's colour still wins. FIRE and the forehead mark keep their own ember colours (they are not drawn here)
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TrailMids[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FanMids[2];
	int32 TrailTone[2] = { -1, -1 };
	FLinearColor TrailSkin[2];
	void ApplyBladeGlow(int32 Hand);
	// a bought blade in its own colours (LGCore/LGBladeSkin.h): vent, steel, links and the forearm's coil. For his own blade it touches
	// nothing; taken off, every value it had set goes back to the material's own
	void ApplySkin(int32 Hand);
	FLinearColor SkinHue() const;
	LGCore::BladeSkin Skin{};
	bool bSkin = false, bSkinSet[2] = { false, false };
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoilMids[2];
	bool BladeEmberNow() const;
	int32 ThrownLinks[2] = { 0, 0 }, WarmLinks[2] = { 0, 0 }, WarmLinksR4[2] = { 0, 0 };
	// how far each fist is turned onto its brand's handle (0..1, eased) and, for the QA, how closed it is (the
	// middle fingertip's distance from the wrist, cm: about 17 open, 9-12 closed on the handle)
	float GripTurn[2] = { 0.f, 0.f }, FistTip[2] = { 0.f, 0.f };
	void ApplyLook(int32 Hand);
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Trails[2];
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Embers[2];
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Flames[2];
	void TickFlames(int32 Hand, float Dt);
	bool bAblaze = false, bFlaming[2] = { false, false };
	float FlameOut[2] = { 0.f, 0.f };
	FVector FlameWas[2] = { FVector::ZeroVector, FVector::ZeroVector }, FlameLean[2] = { FVector::ZeroVector, FVector::ZeroVector };
	// the gloves (17 pieces a hand: three per finger and thumb, the palm, the wrist) and the thrown brands' spark
	// clocks; the trail a thin streak (18% of its width)
	static constexpr int32 GlovePieces = 20; // (and three more over the palm's sides and the thumb's root)
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> GloveParts;
	// the brands' own key light (lighting channel 2, nothing else on it), turned each frame from the view the
	// player actually sees; and the authored fists (spec 5.1) that replace the composed glove pieces
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> BrandKey;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> BrandRim;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> BrandFill;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Fists[2];
	void TickBrandKey();
	void PlaceFists();
	// hides any hand or forearm part that was not placed this frame (never drawn at the world origin)
	void HideStrays();
	TSet<FName> StrayLogged;
	double WrapLogAt = -1.0;
	float SparkClock[2] = { 0.f, 0.f };
	FVector HandBone(const class USkeletalMeshComponent* Mesh, const FName& Name) const;
	void PlaceGloves();
	float TrailK() const;

	// ---- ----
	struct FSpark { FVector P, V; float Age = 0.f, Life = 0.3f; bool bStreak = true; float Size = 2.f; float Gravity = 600.f; };
	TArray<FSpark> Sparks;
	float EmberClock[2] = { 0.f, 0.f };
	float HeroH = 180.f;
	FVector GripAt[2] = { FVector::ZeroVector, FVector::ZeroVector };
	// the carry / guard IK: the wrist target (actor space) the grip centre is walked onto, and the weights
	FVector WristTargetLocal[2] = { FVector::ZeroVector, FVector::ZeroVector };
	bool bWristInit[2] = { false, false };
	float GuardW = 0.f;
	bool bThrust[2] = { false, false }, bSpin[2] = { false, false };
	// the current move's path kind for each hand (LGCore::EPathKind as a number) and whether the slam has struck
	int32 KindNow[2] = { 0, 0 };
	float ReachSpeed[2] = { 0.f, 0.f };
	float OutClock[2] = { 0.f, 0.f };
	FVector TipLocal = FVector::ZeroVector;
	struct FTip { FVector P; float Age; float Across; };
	TArray<FTip> Tips[2];
	FVector LastTip[2] = { FVector::ZeroVector, FVector::ZeroVector };
	double LastHitAt = -100.0;
	FVector LastHitPos = FVector::ZeroVector;
	bool bMask = false;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GripMids[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GloveMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GloveLeatherMid;
	int32 GloveMatNow = -1;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SparkMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SparkMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClipMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MaskSolid;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SparkMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> EdgeClones[2];
	// spec v2 5.2: the leather wrap under the coil, the gauntlet cuff to the iron cuff, in the glove's leather
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Wraps[2];
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> HitLights;
	TArray<float> HitLightLeft;
	TArray<UMaterialInterface*> SavedBrandMats[2];
	TArray<FVector> Drawn[2];
	void TickR8(float Dt);
	void UpdateCarry(int32 Hand, float Dt);
	void EmitEmbers(int32 Hand, float Dt);
	void StepSparks(float Dt);
	void DrawSparks();
	// the sparks and the hit lights go on to their own end, the blades in his hands or put away
	void TickLeftSparks(float Dt);
	void DrawTipStreak(int32 Hand, FChain& C, float Dt);
};
