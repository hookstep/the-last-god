// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGBossLook.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGFX.h"
#include "LGFlamesRuntime.h"
#include "LGCameraGuard.h"
#include "LGTypes.h"

#include "Animation/AnimInstance.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	TSharedPtr<FJsonObject> BossEntry(const FString& Key)
	{
		// read and parsed once (32 KB from the pak, twice for every foe spawned: a wave of eight read it sixteen
		// times in its spawn frame)
		static TSharedPtr<FJsonObject> Root;
		if (!Root.IsValid())
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Bosses.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { Root.Reset(); return nullptr; }
		}
		const TSharedPtr<FJsonObject>* E = nullptr;
		return Root->TryGetObjectField(Key, E) ? *E : nullptr;
	}

	template <typename T> T* LoadPath(const FString& Path)
	{
		const FString Full = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPaths::GetBaseFilename(Path);
		return LoadObject<T>(nullptr, *Full, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, const FVector& Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(Field, A) && A->Num() >= 3) return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		double S;
		if (O->TryGetNumberField(Field, S)) return FVector(S);
		return Default;
	}

	// the bone's reference pose in the mesh's component space
	FTransform BoneCS(const FReferenceSkeleton& Ref, int32 Index)
	{
		FTransform CS = FTransform::Identity;
		for (int32 I = Index; I != INDEX_NONE; I = Ref.GetParentIndex(I)) CS = CS * Ref.GetRefBonePose()[I];
		return CS;
	}

	bool IsGlowSlot(const FString& Slot) { return Slot.Contains(TEXT("Glow")) || Slot.Contains(TEXT("Core")); }
}

ULGBossLook::ULGBossLook()
{
	PrimaryComponentTick.bCanEverTick = true;
}

float ULGBossLook::ScaleFor(const FString& Key)
{
	const TSharedPtr<FJsonObject> E = BossEntry(Key);
	double S = 1.0;
	if (E.IsValid()) E->TryGetNumberField(TEXT("scale"), S);
	return static_cast<float>(S);
}

void ULGBossLook::AssetPaths(const FString& Key, TArray<FString>& Out)
{
	const TSharedPtr<FJsonObject> E = BossEntry(Key);
	if (!E.IsValid()) return;
	const auto Add = [&Out](const FString& Path) { if (Path.StartsWith(TEXT("/"))) Out.AddUnique(Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPaths::GetBaseFilename(Path)); };
	FString S;
	if (E->TryGetStringField(TEXT("mesh"), S)) Add(S);
	// (the AnimBP's class, as Dress loads it: a cooked build has no other object of that name)
	if (E->TryGetStringField(TEXT("anim"), S) && S.StartsWith(TEXT("/"))) Out.AddUnique(FString::Printf(TEXT("%s.%s_C"), *S, *FPaths::GetBaseFilename(S)));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!E->TryGetArrayField(TEXT("parts"), List)) return;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr;
		if (!P.IsValid()) continue;
		if (P->TryGetStringField(TEXT("mesh"), S)) Add(S);
		if (const TSharedPtr<FJsonObject>* Mats = nullptr; P->TryGetObjectField(TEXT("materials"), Mats) && Mats)
			for (const auto& M : (*Mats)->Values)
				if (M.Value.IsValid() && M.Value->TryGetString(S)) Add(S);
	}
}

bool ULGBossLook::Dress(USkeletalMeshComponent* Body, const FString& Key)
{
	const TSharedPtr<FJsonObject> E = BossEntry(Key);
	if (!E.IsValid() || !Body) return false;
	FString S;
	if (E->TryGetStringField(TEXT("body"), S)) LG::ApplyCharacter(Body, *S);
	// a built body can carry its own weapon too (the Wickeye's bow)
	E->TryGetBoolField(TEXT("ownWeapon"), bOwnWeapon);
	// a hero body (Scripts/build_v06.py heroes): its own mesh and skeleton, already on its own materials, and its
	// AnimBP (the driver's pose retargeted to it, its own clips over that: LGAnim's AnimMapV06.csv)
	if (E->TryGetStringField(TEXT("mesh"), S))
	{
		if (USkeletalMesh* M = LoadPath<USkeletalMesh>(S))
		{
			Body->SetSkeletalMeshAsset(M);
			// (the raider body's per-slot materials stay on the component as overrides through a mesh swap)
			Body->EmptyOverrideMaterials();
			E->TryGetBoolField(TEXT("ownWeapon"), bOwnWeapon);
			FString A;
			if (E->TryGetStringField(TEXT("anim"), A))
			{
				UClass* C = LoadClass<UAnimInstance>(nullptr, *FString::Printf(TEXT("%s.%s_C"), *A, *FPaths::GetBaseFilename(A)), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (C) Body->SetAnimInstanceClass(C);
				else UE_LOG(LogLastGod, Warning, TEXT("BossLook %s: no AnimBP %s"), *Key, *A);
			}
		}
		else UE_LOG(LogLastGod, Warning, TEXT("BossLook %s: no mesh %s"), *Key, *S);
	}
	if (E->HasField(TEXT("bodyScale"))) Body->SetRelativeScale3D(Vec(E, TEXT("bodyScale"), FVector::OneVector));
	if (E->TryGetStringField(TEXT("bodyMaterial"), S))
		if (UMaterialInterface* M = LoadPath<UMaterialInterface>(S))
			for (int32 I = 0; I < Body->GetNumMaterials(); ++I) Body->SetMaterial(I, M);
	// loop 28: per slot, by a part of the slot's name ("Skin", "Leather"...), over bodyMaterial: the Drowned keep
	// their gear under the wet and frost (one water material over the whole body read as "grey mannequins")
	const TSharedPtr<FJsonObject>* SlotMats = nullptr;
	if (E->TryGetObjectField(TEXT("slotMaterials"), SlotMats))
	{
		const TArray<FName> Names = Body->GetMaterialSlotNames();
		for (int32 I = 0; I < Names.Num(); ++I)
			for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*SlotMats)->Values)
				if (Names[I].ToString().Contains(It.Key))
				{
					if (UMaterialInterface* M = LoadPath<UMaterialInterface>(It.Value->AsString())) Body->SetMaterial(Body->GetMaterialIndex(Names[I]), M);
					break;
				}
	}
	// (part 13: "hideSlots": what of the body is not his: the hollow knight's helm and hammer on a later boss)
	const TArray<TSharedPtr<FJsonValue>>* HideJ = nullptr;
	if (E->TryGetArrayField(TEXT("hideSlots"), HideJ))
	{
		TArray<FString> Off;
		for (const TSharedPtr<FJsonValue>& V : *HideJ) Off.Add(V->AsString());
		LG::ShowSlots(Body, Off, false);
	}
	// ("two or three upright bars cut through chin and jaw". The hollow knight's hood has four cloth strips hanging
	// from its brim right before its opening; they are part of the torso's slot, so no slot takes them away.
	// "hideBones": the bones whose skin, with everything that hangs under them, is not drawn on this look: a face set
	// inside the hood is seen between the brim's edges)
	if (E->TryGetArrayField(TEXT("hideBones"), HideJ))
		for (const TSharedPtr<FJsonValue>& V : *HideJ)
		{
			const FName HideBone(*V->AsString());
			if (Body->GetBoneIndex(HideBone) != INDEX_NONE) Body->HideBoneByName(HideBone, PBO_None);
			else UE_LOG(LogLastGod, Warning, TEXT("BossLook %s: no bone %s to hide"), *Key, *HideBone.ToString());
		}
	for (int32 I = 0; I < Body->GetNumMaterials(); ++I)
		if (UMaterialInstanceDynamic* D = Body->CreateDynamicMaterialInstance(I)) BodyMats.Add(D);
	// a built body's own slots recoloured ("slotTints": {part of the slot's name: [r, g, b]}, the raider
	// materials' Tint, as the scenes' people are; "ember": their EmberIntensity): the drake's knight in bright steel
	const TSharedPtr<FJsonObject>* SlotTints = nullptr;
	double EmberJ = -1.0;
	E->TryGetNumberField(TEXT("ember"), EmberJ);
	if (E->TryGetObjectField(TEXT("slotTints"), SlotTints) || EmberJ >= 0.0)
	{
		const TArray<FName> Names = Body->GetMaterialSlotNames();
		for (int32 I = 0; I < Names.Num(); ++I)
		{
			UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(I));
			if (!D) continue;
			if (SlotTints)
				for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*SlotTints)->Values)
					if (Names[I].ToString().Contains(It.Key))
					{
						const TArray<TSharedPtr<FJsonValue>>& C = It.Value->AsArray();
						if (C.Num() >= 3) D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(C[0]->AsNumber(), C[1]->AsNumber(), C[2]->AsNumber(), 1.f));
						break;
					}
			if (EmberJ >= 0.0 && Names[I].ToString().Contains(TEXT("Ember"))) D->SetScalarParameterValue(TEXT("EmberIntensity"), static_cast<float>(EmberJ));
		}
	}
	const TSharedPtr<FJsonObject>* G = nullptr;
	if (E->TryGetObjectField(TEXT("glow"), G))
	{
		const FVector C = Vec(*G, TEXT("color"), FVector(0.2, 0.5, 1.0));
		GlowColor = FLinearColor(C.X, C.Y, C.Z);
		double V;
		if ((*G)->TryGetNumberField(TEXT("base"), V)) GlowBase = V;
		if ((*G)->TryGetNumberField(TEXT("peak"), V)) GlowPeak = V;
		if ((*G)->TryGetNumberField(TEXT("light"), V)) GlowLightPeak = V;
	}
	const TSharedPtr<FJsonObject>* RimJ = nullptr;
	if (E->TryGetObjectField(TEXT("rim"), RimJ))
	{
		const FVector C = Vec(*RimJ, TEXT("color"), FVector(0.8, 0.95, 1.0));
		RimColor = FLinearColor(C.X, C.Y, C.Z);
		double V = 0.0;
		if ((*RimJ)->TryGetNumberField(TEXT("candela"), V)) RimCandela = V;
		if (RimCandela > 0.f && !RimLight)
		{
			RimLight = NewObject<UPointLightComponent>(GetOwner());
			RimLight->SetupAttachment(GetOwner()->GetRootComponent());
			RimLight->SetIntensityUnits(ELightUnits::Candelas);
			RimLight->SetAttenuationRadius(520.f);
			RimLight->SetCastShadows(false);
			RimLight->SetLightColor(RimColor);
			RimLight->SetIntensity(RimCandela);
			RimLight->LightingChannels.bChannel0 = false;
			RimLight->LightingChannels.bChannel1 = true;
			RimLight->SetUsingAbsoluteLocation(true);
			RimLight->RegisterComponent();
		}
	}
	const TSharedPtr<FJsonObject>* KeyJ = nullptr;
	if (E->TryGetObjectField(TEXT("key"), KeyJ))
	{
		const FVector C = Vec(*KeyJ, TEXT("color"), FVector(1.0, 0.9, 0.8));
		KeyColor = FLinearColor(C.X, C.Y, C.Z);
		double V = 0.0;
		if ((*KeyJ)->TryGetNumberField(TEXT("candela"), V)) KeyCandela = V;
		if ((*KeyJ)->TryGetNumberField(TEXT("up"), V)) KeyUp = V;
		if (KeyCandela > 0.f && !KeyLight)
		{
			KeyLight = NewObject<UPointLightComponent>(GetOwner());
			KeyLight->SetupAttachment(GetOwner()->GetRootComponent());
			KeyLight->SetIntensityUnits(ELightUnits::Candelas);
			KeyLight->SetAttenuationRadius(900.f);
			KeyLight->SetSourceRadius(60.f);
			KeyLight->SetCastShadows(false);
			KeyLight->SetLightColor(KeyColor);
			KeyLight->SetIntensity(KeyCandela);
			KeyLight->LightingChannels.bChannel0 = false;
			KeyLight->LightingChannels.bChannel1 = true;
			KeyLight->SetUsingAbsoluteLocation(true);
			KeyLight->RegisterComponent();
		}
	}
	if (E->TryGetStringField(TEXT("hit"), S)) HitEvent = FName(*S);
	// the parts, each placed where the entry says in the mesh's space at the reference pose (relative to its bone's
	// origin unless "abs"), then carried by the bone
	if (!Body->GetSkeletalMeshAsset()) return false; // (no model in this repository: he keeps the plain body he has)
	const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	int32 Made = 0;
	if (E->TryGetArrayField(TEXT("parts"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> P = V->AsObject();
			if (!P.IsValid()) continue;
			UStaticMesh* Mesh = LoadPath<UStaticMesh>(P->GetStringField(TEXT("mesh")));
			const FName Bone(*P->GetStringField(TEXT("bone")));
			const int32 Index = Ref.FindBoneIndex(Bone);
			if (!Mesh || Index == INDEX_NONE)
			{
				UE_LOG(LogLastGod, Warning, TEXT("BossLook %s: part %s on %s missing"), *Key, *P->GetStringField(TEXT("mesh")), *Bone.ToString());
				continue;
			}
			const FTransform CS = BoneCS(Ref, Index);
			bool bAbs = false;
			P->TryGetBoolField(TEXT("abs"), bAbs);
			const FVector At = Vec(P, TEXT("at"), FVector::ZeroVector), R = Vec(P, TEXT("rot"), FVector::ZeroVector);
			FTransform Want(FRotator(R.X, R.Y, R.Z), bAbs ? At : CS.GetLocation() + At, Vec(P, TEXT("scale"), FVector::OneVector));
			// "along": <child bone>, "t": the part laid along the limb from this bone to that one (its X down the
			// limb, its Z as near the mesh's up as it can be), "rot" then turning it about that frame
			FString Along;
			if (P->TryGetStringField(TEXT("along"), Along))
				if (const int32 Child = Ref.FindBoneIndex(FName(*Along)); Child != INDEX_NONE)
				{
					const FTransform CS2 = BoneCS(Ref, Child);
					double T = 0.5;
					P->TryGetNumberField(TEXT("t"), T);
					const FVector Dir = (CS2.GetLocation() - CS.GetLocation()).GetSafeNormal();
					const FQuat Base = FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).ToQuat();
					Want.SetRotation(Base * FQuat(FRotator(R.X, R.Y, R.Z)));
					Want.SetLocation(FMath::Lerp(CS.GetLocation(), CS2.GetLocation(), T) + At);
				}
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
			C->SetStaticMesh(Mesh);
			C->SetupAttachment(Body, Bone);
			// "local": at / rot straight in the bone's own space (a held weapon, as the raiders' axes are)
			bool bLocal = false;
			P->TryGetBoolField(TEXT("local"), bLocal);
			C->SetRelativeTransform(bLocal ? FTransform(FRotator(R.X, R.Y, R.Z), At, Want.GetScale3D()) : Want.GetRelativeTransform(CS));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
			C->bAffectDistanceFieldLighting = false;
			C->LightingChannels.bChannel1 = true;
			bool bShadow = true;
			P->TryGetBoolField(TEXT("shadow"), bShadow);
			C->SetCastShadow(bShadow);
			// (part 13: a later boss's "..._Wet" net hangs only once she is wet: her fight brings it out, ALGQessal::DressFor. In a scene nobody
			// did, and it hung over the dry one and shut her face in every line she speaks)
			if (Mesh->GetName().EndsWith(TEXT("_Wet"))) C->SetVisibility(false);
			const TSharedPtr<FJsonObject>* Mats = nullptr;
			P->TryGetObjectField(TEXT("materials"), Mats);
			const TArray<FName> Slots = C->GetMaterialSlotNames();
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			{
				const FString Slot = Slots.IsValidIndex(I) ? Slots[I].ToString() : FString();
				if (Mats)
					for (const auto& KV : (*Mats)->Values)
						if (Slot.Contains(KV.Key))
							if (UMaterialInterface* M = LoadPath<UMaterialInterface>(KV.Value->AsString())) C->SetMaterial(I, M);
				if (UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(I))
				{
					if (IsGlowSlot(Slot))
					{
						// "glowScale": a part's glow against the weak point's (a helm's slit is not the core)
						double GS = 1.0;
						P->TryGetNumberField(TEXT("glowScale"), GS);
						GlowMats.Add(D);
						GlowScales.Add(static_cast<float>(GS));
					}
					else BurnMats.Add(D);
				}
			}
			C->RegisterComponent();
			Parts.Add(C);
			bool bWeak = false;
			if (P->TryGetBoolField(TEXT("weak"), bWeak) && bWeak) WeakPart = C;
			++Made;
		}
	// (part 13, the first look: "a later boss has no face": one saw the crown of her crust while she spoke. "face": a head of the game's
	// people in the front of her crust, on her head bone: {"key": whose (Faces/<key>/SKM_<key>_Face), "bone", "at": where that
	// head's own head bone lies from hers (cm, the mesh's space at the reference pose, +Y her front), "rot", "scale", "tint":
	// times its skin's own}. It keeps its own pose (her bones are not a person's), so it turns and nods with her head bone; it
	// is tagged as every speaking head is, so the words open its mouth (ULGFaceComponent::TickOtherSpeaker)
	const TSharedPtr<FJsonObject>* FaceJ = nullptr;
	if (E->TryGetObjectField(TEXT("face"), FaceJ))
	{
		const FString FaceKey = (*FaceJ)->GetStringField(TEXT("key"));
		const FName Bone(*(*FaceJ)->GetStringField(TEXT("bone")));
		const int32 Index = Ref.FindBoneIndex(Bone);
		USkeletalMesh* FaceMesh = LoadPath<USkeletalMesh>(FString::Printf(TEXT("/Game/Characters/Faces/%s/SKM_%s_Face"), *FaceKey, *FaceKey));
		const int32 Own = FaceMesh ? FaceMesh->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
		if (Index == INDEX_NONE || Own == INDEX_NONE)
		{
			UE_LOG(LogLastGod, Warning, TEXT("BossLook %s: no face %s on %s"), *Key, *FaceKey, *Bone.ToString());
		}
		else
		{
			const FTransform CS = BoneCS(Ref, Index);
			const FVector R = Vec(*FaceJ, TEXT("rot"), FVector::ZeroVector), Size = Vec(*FaceJ, TEXT("scale"), FVector::OneVector);
			const FQuat Turn = FRotator(R.X, R.Y, R.Z).Quaternion();
			const FVector OwnHead = BoneCS(FaceMesh->GetRefSkeleton(), Own).GetLocation();
			const FTransform Want(Turn, CS.GetLocation() + Vec(*FaceJ, TEXT("at"), FVector::ZeroVector) - Turn.RotateVector(OwnHead * Size), Size);
			USkeletalMeshComponent* Face = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("BossFace"));
			Face->ComponentTags.Add(TEXT("MetaFace"));
			Face->SetSkeletalMeshAsset(FaceMesh);
			Face->SetupAttachment(Body, Bone);
			Face->SetRelativeTransform(Want.GetRelativeTransform(CS));
			Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Face->SetGenerateOverlapEvents(false);
			Face->SetCastShadow(false);
			Face->LightingChannels = Body->LightingChannels;
			Face->LightingChannels.bChannel1 = true;
			Face->bUseAttachParentBound = true;
			Face->RegisterComponent();
			// (no hair cards and no brow cards: her hair is under the crust, her brows are painted)
			LG::ShowSlots(Face, { TEXT("M_Arin_Hair"), TEXT("Hair"), TEXT("M_Arin_Brow"), TEXT("Brow") }, false);
			if ((*FaceJ)->HasField(TEXT("tint")))
			{
				const FVector Tone = Vec(*FaceJ, TEXT("tint"), FVector::OneVector);
				// (the paint, and the warm colour skin lets through: that one untoned kept a green face orange)
				for (int32 Slot = 0; Slot < Face->GetNumMaterials(); ++Slot)
					for (const TCHAR* Param : { TEXT("HeadTint"), TEXT("BodyTint"), TEXT("SubsurfaceColor") })
						if (FLinearColor Was; Face->GetMaterial(Slot) && Face->GetMaterial(Slot)->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Was))
							if (UMaterialInstanceDynamic* M = Face->CreateDynamicMaterialInstance(Slot))
							{
								M->SetVectorParameterValue(Param, FLinearColor(Was.R * Tone.X, Was.G * Tone.Y, Was.B * Tone.Z, Was.A));
								UE_LOG(LogLastGod, Log, TEXT("BossLook %s: face slot %d %s %s times %s"), *Key, Slot, Param, *Was.ToString(), *Tone.ToCompactString());
							}
			}
			// ("flat": the share of its own paint a head shows unlit (FlatLit, made for a face in daylight) times this. In her dark hood
			// that share stood out plain orange whatever the tone, the tone falls on the lit share alone: 0 leaves her face to the
			// hall's light as her bronze is)
			if (double Flat = 1.0; (*FaceJ)->TryGetNumberField(TEXT("flat"), Flat))
				for (int32 Slot = 0; Slot < Face->GetNumMaterials(); ++Slot)
					if (float Was = 0.f; Face->GetMaterial(Slot) && Face->GetMaterial(Slot)->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("FlatLit")), Was))
						if (UMaterialInstanceDynamic* M = Face->CreateDynamicMaterialInstance(Slot))
						{
							M->SetScalarParameterValue(TEXT("FlatLit"), Was * static_cast<float>(Flat));
							UE_LOG(LogLastGod, Log, TEXT("BossLook %s: face slot %d self-lit %.2f times %.2f"), *Key, Slot, Was, Flat);
						}
		}
	}
	// the weak point's own light
	if (WeakPart)
	{
		GlowLight = NewObject<UPointLightComponent>(GetOwner());
		GlowLight->SetupAttachment(WeakPart);
		GlowLight->SetRelativeLocation(FVector(0, 0, 0));
		GlowLight->SetIntensityUnits(ELightUnits::Candelas);
		GlowLight->SetAttenuationRadius(700.f);
		GlowLight->SetCastShadows(false);
		GlowLight->SetLightColor(GlowColor);
		GlowLight->SetIntensity(0.f);
		GlowLight->RegisterComponent();
	}
	// loop 16: a kind's resting frost (the Drowned: a white rime crust over the water; loops 12-15 "translucent,
	// featureless blue blobs")
	double FB = 0.0;
	if (E->TryGetNumberField(TEXT("frost"), FB)) FrostBase = static_cast<float>(FB);
	// looping auras (mist off the black water, embers off the core)
	if (E->TryGetArrayField(TEXT("auras"), List))
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject> A = V->AsObject();
				if (!A.IsValid()) continue;
				double Sc = 1.0;
				A->TryGetNumberField(TEXT("scale"), Sc);
				FString B;
				A->TryGetStringField(TEXT("bone"), B);
				// (the Thornwarden's fire aura off its head, onto its chest at half the size: it sat over its own face
				// in most frames of its fight)
				if (LGUE3::R11On() && A->GetStringField(TEXT("event")) == TEXT("thornFire") && B == TEXT("head")) { B = TEXT("spine_03"); Sc *= 0.5 / 0.7; }
				// (the film team: the crowned giant's fire was large soft patches over his face and chest where every other fire
				// has a cut edge. The same places burn in the game's own fire: one draw each where it was two, a twelfth of the area.
				// A later boss keeps the old one at its chest. By the entry's size and the body's own front, its +Y: a scene's giant is dressed
				// before he is given his size, and his actor stands a quarter turn off the way he faces)
				if (Key.StartsWith(TEXT("Thornwarden")) && LGFlames::On() && A->GetStringField(TEXT("event")) == TEXT("thornFire"))
				{
					const bool bCore = B.StartsWith(TEXT("spine")) && WeakPart; // (the chest's lick rises off the ember core, wherever he bends)
					const std::vector<LGCore::Flames::Card> Cards = LGCore::Flames::Own(bCore, static_cast<float>(Sc) * ScaleFor(Key), LGFlames::Low(), 7 + Fires.Num());
					if (UProceduralMeshComponent* F = LGFlames::Light(GetOwner(), bCore ? static_cast<USceneComponent*>(WeakPart) : Body, bCore ? NAME_None : FName(*B), bCore ? WeakPart->GetComponentLocation() : FVector::ZeroVector, static_cast<float>(Body->GetRightVector().Rotation().Yaw), Cards)) { Fires.Add(F); continue; }
				}
				Auras.Append(FX->SpawnAttached(FName(*A->GetStringField(TEXT("event"))), Body, B.IsEmpty() ? NAME_None : FName(*B), Sc));
			}
	UE_LOG(LogLastGod, Log, TEXT("BossLook %s: %d parts, %d glow / %d other materials, %d auras, %d fires"), *Key, Made, GlowMats.Num(), BurnMats.Num() + BodyMats.Num(), Auras.Num(), Fires.Num());
	return true;
}

void ULGBossLook::OnHit(const FVector& At, const FRotator& Blow, float Weight)
{
	HitFlash = 1.f;
	if (!HitEvent.IsNone())
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(HitEvent, At, Blow, Weight, 1.f);
}

void ULGBossLook::Extinguish()
{
	for (UNiagaraComponent* N : Auras)
		if (N) N->Deactivate();
	// (once: it is asked for every frame of some deaths)
	if (FiresOut <= 0.f)
		for (UProceduralMeshComponent* F : Fires) LGFlames::Burn(F, 0.f, 0.5f);
	FiresOut = FMath::Max(FiresOut, KINDA_SMALL_NUMBER);
	GlowTarget = 0.f;
	BurnTarget = 0.f;
}

FVector ULGBossLook::WeakPoint() const
{
	return WeakPart ? WeakPart->GetComponentLocation() : GetOwner()->GetActorLocation();
}

void ULGBossLook::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(Dt, TickType, ThisTickFunction);
	// (real time: hit-stop must not freeze the flash, see the v0.3 crescent)
	Dt = FMath::Min(FApp::GetDeltaTime(), 0.1);
	Glow = FMath::FInterpTo(Glow, GlowTarget, Dt, 7.f);
	Frost = FMath::FInterpTo(Frost, FMath::Max(FrostTarget, FrostBase), Dt, 4.f);
	Burn = FMath::FInterpTo(Burn, BurnTarget, Dt, 5.f);
	HitFlash = FMath::Max(0.f, HitFlash - Dt * 7.f);
	if (Fires.Num())
	{
		// (upright, and behind him whichever way he turns)
		if (FiresOut > 0.f && (FiresOut += GetWorld()->GetDeltaSeconds()) > 0.8f)
		{
			for (UProceduralMeshComponent* F : Fires) if (F) F->DestroyComponent();
			Fires.Reset();
		}
		for (UProceduralMeshComponent* F : Fires) if (F && F->GetAttachParent()) F->SetWorldRotation(FRotator(0.f, F->GetAttachParent()->GetRightVector().Rotation().Yaw, 0.f));
	}
	const float T = GetWorld()->GetRealTimeSeconds();
	const float Pulse = Glow * (0.82f + 0.18f * FMath::Sin(T * 7.f));
	for (int32 I = 0; I < GlowMats.Num(); ++I)
	{
		GlowMats[I]->SetScalarParameterValue(TEXT("Intensity"), (GlowBase + (GlowPeak - GlowBase) * Pulse) * (GlowScales.IsValidIndex(I) ? GlowScales[I] : 1.f));
		GlowMats[I]->SetVectorParameterValue(TEXT("Color"), GlowColor);
	}
	for (TArray<TObjectPtr<UMaterialInstanceDynamic>>* L : { &BodyMats, &BurnMats })
		for (UMaterialInstanceDynamic* M : *L)
		{
			M->SetScalarParameterValue(TEXT("Frost"), Frost);
			M->SetScalarParameterValue(TEXT("Burn"), Burn);
			M->SetScalarParameterValue(TEXT("Flash"), HitFlash);
		}
	if (GlowLight) GlowLight->SetIntensity(GlowLightPeak * Pulse);
	if (RimLight)
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			// (2.2 m beyond her from the lens and 2 m up: it lights the edges of her the camera sees)
			const FVector At = GetOwner()->GetActorLocation();
			const FVector Away = (At - PCM->GetCameraLocation()).GetSafeNormal2D();
			RimLight->SetWorldLocation(At + Away * 220.f + FVector(0.f, 0.f, 200.f));
			RimLight->SetVisibility(!GetOwner()->IsHidden());
			RimLight->SetIntensity(RimCandela * (1.f + 1.5f * LightBoost));
		}
	if (KeyLight)
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			// (between him and the lens, a little to the lens's left and KeyUp over his feet: his face and chest)
			const FVector At = GetOwner()->GetActorLocation();
			const FVector ToLens = (PCM->GetCameraLocation() - At).GetSafeNormal2D();
			const FVector Left = FVector::CrossProduct(ToLens, FVector::UpVector);
			const float S = GetOwner()->GetActorScale3D().X;
			KeyLight->SetWorldLocation(At + ToLens * 260.f * S + Left * 90.f * S + FVector(0.f, 0.f, KeyUp * S));
			KeyLight->SetVisibility(!GetOwner()->IsHidden());
			KeyLight->SetIntensity(KeyCandela * (1.f + 0.6f * LightBoost));
		}
}
