// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGAnim.h"
#include "Misc/PackageName.h"
#include "LastGod.h"
#include "LGCore/LGFrameBudget.h"
#include "LGCore/LGForearm.h"
#include "LGCore/LGForearmMask.h"
#include "ProceduralMeshComponent.h"
#include "AnimationRuntime.h"
#include "LGCore/LGMoveTable.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

#include "LGTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "LGHeadAnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GroomComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Engine/AssetManager.h"

bool LG::ApplyCharacter(USkeletalMeshComponent* Mesh, const TCHAR* Name)
{
	USkeletalMesh* Body = Mesh ? LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Characters/V02/%s/SKM_%s.SKM_%s"), Name, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (!Body) return false;
	Mesh->SetSkeletalMeshAsset(Body);
	for (const FName& Slot : Mesh->GetMaterialSlotNames())
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Characters/V02/%s/MI_%s_%s.MI_%s_%s"), Name, Name, *Slot.ToString(), Name, *Slot.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet))
			Mesh->SetMaterialByName(Slot, M);
	return true;
}

static TAutoConsoleVariable<int32> CVarMetaFace(TEXT("lg.MetaFace"), 0, TEXT("0 = the body's own head, 1 = people wear their own faces (Content/Characters/Faces)"));

// Arin's head on its own switch (lg.MetaFace stays the villagers' and the older faces'): 7 = the v7 head
// (/Game/Characters/Faces/ArinV7: its neck ring welded to the body's own neck loop, same positions, normals and weights,
// the skin on the body's shading with a blend to the body's own skin at the join, hair cards on M_ArinV7_Hair), 6 = the
// v6 face (/Game/Characters/Faces/ArinV6, kept for comparison), 0 = the body's own head. -devArinHead=<n> on the command
// line (UECommandLine.txt on a phone)
// (7 by default, round E, on feat/arin-v7: the painted head v7t with the long beard on its bone chain met the
// director's rule: the pose set clean outside the two swings, the tests passing, the self-lit skin following each
// level's light. 0 is the way back. Until then it was 0: the v6 head failed the ship bar that morning, a visible
// neck-to-chest seam and a flat beard in close shots. Not yet run in a cooked build or on a phone)
static TAutoConsoleVariable<int32> CVarArinHead(TEXT("lg.ArinHead"), 7, TEXT("Arin's head: 7 = the v7 head (Content/Characters/Faces/ArinV7L with the long beard, ArinV7 with the short one), 6 = the v6 face (ArinV6, not cooked), 0 = the body's own head"));

int32 LG::ArinHead()
{
	static int32 FromCmd = -1;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devArinHead="), FromCmd); }
	return FromCmd >= 0 ? FromCmd : CVarArinHead.GetValueOnGameThread();
}

// The v7 head's beard: 1 = the long beard (Faces/ArinV7L, the same head with another beard, face paint under it and beard
// texture), 0 = the short boxed beard (Faces/ArinV7). The long one is the default, the short one the fallback. -devArinBeard=<n> on the command line. Only read when
// lg.ArinHead is 7; a missing long-beard head falls back to the short one
static TAutoConsoleVariable<int32> CVarArinBeard(TEXT("lg.ArinBeard"), 1, TEXT("The v7 head's beard: 1 = long (Faces/ArinV7L, the default), 0 = short (Faces/ArinV7)"));

int32 LG::ArinBeard()
{
	static int32 FromCmd = -1;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devArinBeard="), FromCmd); }
	return FromCmd >= 0 ? FromCmd : CVarArinBeard.GetValueOnGameThread();
}

// Faces/FatherV1 is Arin's approved v7y head, long
// beard and all, aged to about sixty in its own files: hollower cheeks, brows lower over heavier lids, wrinkles in the
// geometry, the normal map and the paint, grey-white hair, beard and brows, the forehead mark smaller and faded. Same
// skeleton, morphs and neck join as Arin's, so it sits on the same body. 0 puts every father scene back as it was
static TAutoConsoleVariable<int32> CVarFatherHead(TEXT("lg.FatherHead"), 1, TEXT("The father's head: 1 = Faces/FatherV1 (Arin's head aged to about sixty, on Arin's body in every father scene), 0 = as before (the body's own head in Chapter I, the raider body in Book Two)"));

int32 LG::FatherHead()
{
	static int32 FromCmd = -1;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devFatherHead="), FromCmd); }
	return FromCmd >= 0 ? FromCmd : CVarFatherHead.GetValueOnGameThread();
}

USkeletalMeshComponent* LG::DressFatherHead(USkeletalMeshComponent* Body)
{
	if (!Body || FatherHead() == 0) return nullptr;
	if (AActor* Owner = Body->GetOwner())
	{
		const TArray<UActorComponent*> Have = Owner->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace"));
		if (Have.Num() > 0) return Cast<USkeletalMeshComponent>(Have[0]);
	}
	return AttachMetaFace(Body, TEXT("FatherV1"), true);
}

UMaterialInterface* LG::FatherArm()
{
	if (FatherHead() != 0)
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Faces/FatherV1/MI_FatherV1_Arm.MI_FatherV1_Arm"), nullptr, LOAD_NoWarn | LOAD_Quiet)) return M;
	return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/V02/Arin/MI_Arin_FatherArm.MI_Arin_FatherArm"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// Saska's and the raiders' own heads (Arin's v7 head reshaped and repainted
// into three other people, joined to each raider body's neck). Their hair cards are not drawn: every one of them wears a hood
// or a cowl over the crown
// (Saska's is on: under the raider's hood its own head has no eyes, only the slits its ember marks light, and hers is a
// woman's face now, both its eyes on every level of detail: Tools/drumback/elder/granny.py and soft_tex.py)
static TAutoConsoleVariable<int32> CVarHeadSaska(TEXT("lg.HeadSaska"), 1, TEXT("Saska's own head: 1 = Faces/SaskaV1 on her RaiderC body, 0 = the body's own head"));
// (Pim's too: a boy of nine asks "(line)" into the lens with no eyes; Saska's head made a child's, granny.py's GCHILD)
static TAutoConsoleVariable<int32> CVarHeadPim(TEXT("lg.HeadPim"), 1, TEXT("Pim's own head: 1 = Faces/PimV1 on his RaiderC body, 0 = the body's own head"));
static TAutoConsoleVariable<int32> CVarHeadRaiderA(TEXT("lg.HeadRaiderA"), 0, TEXT("The raider-A people's head (Neighbour, Keeper, Townsman): 1 = Faces/RaiderAV1, 0 = the body's own head"));
static TAutoConsoleVariable<float> CVarSaskaHoodUp(TEXT("lg.SaskaHoodUp"), 2.5f, TEXT("cm Saska's hood rides up over her own head (1.0.42)"));
static TAutoConsoleVariable<int32> CVarSaskaBrowCards(TEXT("lg.SaskaBrowCards"), 0, TEXT("Saska's brow hair cards: 0 = only her painted (thinned) brows; the cards drew a man's frown over them (1.0.42)"));
static TAutoConsoleVariable<float> CVarSaskaHoodScale(TEXT("lg.SaskaHoodScale"), 1.04f, TEXT("Saska's hood's size over her own head (1.0.42)"));
static TAutoConsoleVariable<int32> CVarHeadRaiderB(TEXT("lg.HeadRaiderB"), 0, TEXT("The raider-B people's head (Smith, Tallow, Carter, Merchant, the Raincallers): 1 = Faces/RaiderBV1, 0 = the body's own head"));

static TAutoConsoleVariable<int32> CVarHeadJorn(TEXT("lg.HeadJorn"), 1, TEXT("part 12: Jorn and the Netman have heads and wool of their own; 0: the raider's head in the round-11 hood, as before they were made"));

bool LG::HasOwnHood(const FString& Name, const FString& Mesh)
{
	const LGCore::FrameBudget::PersonHead* Row = LGCore::FrameBudget::OwnHood(TCHAR_TO_UTF8(*Name), TCHAR_TO_UTF8(*Mesh));
	if (!Row || CVarHeadJorn.GetValueOnGameThread() == 0) return false;
	for (const std::string& File : LGCore::FrameBudget::HeadFiles(*Row))
		if (!FPackageName::DoesPackageExist(UTF8_TO_TCHAR(File.c_str())))
		{
			// (once a run for each of the two: they are in scene after scene)
			static TSet<FString> Told;
			if (!Told.Contains(Name)) UE_LOG(LogLastGod, Warning, TEXT("Heads: %s keeps the raider's head and hood: %s is not in this build"), *Name, UTF8_TO_TCHAR(File.c_str()));
			Told.Add(Name);
			return false;
		}
	return true;
}

USkeletalMeshComponent* LG::DressPersonHead(USkeletalMeshComponent* Body, const FString& Name, const FString& Mesh, const FString& WantHead)
{
	if (!Body) return nullptr;
	// (one row a person, LGCore/LGFrameBudget.h: Saska's and Pim's by their names, the others when a scene asks for the
	// head ("r7": {"head": "ElderV1"}) or when lg.HeadRaiderA / B gives it to everybody on that body)
	const LGCore::FrameBudget::PersonHead* Own = nullptr;
	for (const LGCore::FrameBudget::PersonHead& Row : LGCore::FrameBudget::PersonHeads)
	{
		const FString RowKey = UTF8_TO_TCHAR(Row.Key), Who = UTF8_TO_TCHAR(Row.Who);
		if (Mesh != UTF8_TO_TCHAR(Row.Body)) continue;
		const bool bEverybody = (RowKey == TEXT("RaiderAV1") && CVarHeadRaiderA.GetValueOnGameThread() != 0) || (RowKey == TEXT("RaiderBV1") && CVarHeadRaiderB.GetValueOnGameThread() != 0);
		const bool bOff = (RowKey == TEXT("SaskaV1") && CVarHeadSaska.GetValueOnGameThread() == 0) || (RowKey == TEXT("PimV1") && CVarHeadPim.GetValueOnGameThread() == 0);
		// (Hedda and Ketta ask for Saska's head by its key ("r7": {"head": "SaskaV1"}) and never got it, because a row
		// with a name went to that name alone: they spoke with the raider body's own face, pale and without eyes under
		// the hood. A head that is asked for by its key is given: the head only, not the clothes its owner wears with
		// it (bLent, below). Not a head whose own wool stands in place of the hood (Jorn, the Netman, Dharu), and not
		// while its switch is off)
		if (!Who.IsEmpty() && Name != Who && !Row.bOwnHood && !bOff && WantHead == RowKey) { Own = &Row; break; }
		// (part 13: a row by name whose own files are not all there is passed over, so that the head his scene asks for still comes: Dharu keeps the raider's until his own is in)
		if (Who.IsEmpty() ? Name != TEXT("Saska") && (WantHead == RowKey || bEverybody) : Name == Who && !bOff && (!Row.bOwnHood || WantHead.IsEmpty() || HasOwnHood(Name, Mesh))) { Own = &Row; break; }
	}
	if (!Own || (Own->bOwnHood && !HasOwnHood(Name, Mesh))) return nullptr;
	const FString Key = UTF8_TO_TCHAR(Own->Key);
	if (AActor* Owner = Body->GetOwner())
		if (Owner->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace")).Num() > 0) return nullptr;
	// (the body keeps the skin tone its look gave it: a scene's tint on the Skin slot goes onto the headless skin too)
	FLinearColor Tint(1.f, 1.f, 1.f, 1.f);
	const int32 SkinSlot = Body->GetMaterialIndex(TEXT("Skin"));
	const bool bTint = SkinSlot != INDEX_NONE && Body->GetMaterial(SkinSlot) && Body->GetMaterial(SkinSlot)->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
	// (part 12: only a tone the scene gave him goes onto his own face: the raider body's own Tint is a dark brown, 0.23 0.18 0.16, made for
	// that body's paint, and the Netman, whose scenes give his skin none, would have had a nearly black face)
	FLinearColor OwnTone(1.f, 1.f, 1.f, 1.f);
	const UMaterialInstanceDynamic* Toned = bTint ? Cast<UMaterialInstanceDynamic>(Body->GetMaterial(SkinSlot)) : nullptr;
	const bool bTone = Own->bOwnHood && !Own->bOwnTone && Toned && !(Toned->Parent && Toned->Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), OwnTone) && OwnTone.Equals(Tint, 0.004f));
	// (the body's ember marks run up onto its old face, at the eyes and brow: unlit, they showed through the new face as
	// two dark discs in the eyes and two dots on the hood; they go unless this scene lights them)
	float EmberOn = 0.f;
	const int32 EmberSlot = Body->GetMaterialIndex(TEXT("Ember"));
	if (EmberSlot != INDEX_NONE && Body->GetMaterial(EmberSlot)) Body->GetMaterial(EmberSlot)->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("EmberIntensity")), EmberOn);
	USkeletalMeshComponent* Head = AttachMetaFace(Body, *Key, true);
	if (!Head) return nullptr;
	LG::ShowSlots(Head, { TEXT("M_Arin_Hair"), TEXT("Hair") }, false);
	// (the first look at part 12, "Jorn's beard in two colours, like glued on": on a head made from the stocky raider's, the raider's sculpted beard lay as a shell in the
	// hair's material over the beard painted into the skin's, and the two take the light differently: a yellow lump on a brown cheek at night, an orange one at noon. Who has
	// a head by his own name (Jorn, Dharu) wears the painted beard alone, which grows out of the cheek: the shell is not drawn, whether his file still has it or not)
	// (nor on Tallow's: his short beard is painted into his skin)
	if (Own->bOwnHood || Key == TEXT("TallowV1"))
	{
		TArray<FString> BeardShell;
		for (const FName& Slot : Head->GetMaterialSlotNames())
			if (Slot.ToString().StartsWith(TEXT("M_Arin_Beard")) || Slot.ToString() == TEXT("Beard")) BeardShell.Add(Slot.ToString());
		if (BeardShell.Num() > 0) LG::ShowSlots(Head, BeardShell, false);
	}
	// (ElderV1 is SaskaV1's head aged: the same brows painted (grey-white), the same hood fit)
	const bool bPim = Key == TEXT("PimV1");
	// (and Tallow's is the old head's shape in a man's paint)
	const bool bSaskaShape = bPim || Key == TEXT("SaskaV1") || Key == TEXT("ElderV1") || Key == TEXT("TallowV1");
	if (bSaskaShape && CVarSaskaBrowCards.GetValueOnGameThread() == 0) LG::ShowSlots(Head, { TEXT("M_Arin_Brow"), TEXT("Brow") }, false);
	if (EmberOn < 0.05f) LG::ShowSlots(Body, { TEXT("Ember") }, false);
	// (the old woman "in a chain hood and a short-sleeved shirt": her own winter clothes, a tied scarf, a shawl, long
	// sleeves and a skirt on the body's own bones, in place of its cloth and the round-11 hood; Saska's bare arms in the snow:
	// the same long sleeves under her cowl, a cloth round her neck and her hair at the hood's edge; Pim's: sleeves, a cloth wound
	// round his neck, where a child's head on that body left a slit, and a fringe. Scripts/import_elder_wool.py)
	AActor* Wearer = Body->GetOwner();
	USkeletalMeshComponent* OwnWool = nullptr;
	// (who wears another's head by its key keeps her own arms and neck: Saska's sleeves, neck cloth and hair at the hood's edge are Saska's, and Hedda stands in the ice
	// that covers body, head and hood, not a second set of clothes)
	const bool bLent = *Own->Who && Name != UTF8_TO_TCHAR(Own->Who);
	const FString Wear = *Own->Wear && Wearer && !bLent ? FString(UTF8_TO_TCHAR(LGCore::FrameBudget::FaceFile(Own->Key, Own->Wear).c_str())) : FString();
	if (USkeletalMesh* WoolMesh = Wear.IsEmpty() ? nullptr : LoadObject<USkeletalMesh>(nullptr, *(Wear + TEXT(".") + FPaths::GetBaseFilename(Wear)), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		USkeletalMeshComponent* Wool = NewObject<USkeletalMeshComponent>(Wearer, TEXT("OwnClothes"));
		Wool->SetSkeletalMeshAsset(WoolMesh);
		OwnWool = Wool;
		Wool->SetupAttachment(Body);
		Wool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wool->SetCastShadow(Body->CastShadow);
		Wool->LightingChannels = Body->LightingChannels;
		Wool->bUseAttachParentBound = true;
		Wool->RegisterComponent();
		Wool->SetLeaderPoseComponent(Body);
		// (the old woman is dressed from the scarf to the hem: the raider's shirt and iron go; no hood is made for her, LGChapter.cpp)
		// (and his bare arms: her clothes are drawn in on his shoulders now. Her face has its own neck, his hands are gloved)
		if (Own->bCovers) LG::ShowSlots(Body, { TEXT("Cloth"), TEXT("Metal"), TEXT("Skin") }, false);
		// (his sleeves have the colour this scene gives his coat: a red coat has red sleeves)
		FLinearColor Coat;
		const int32 CoatSlot = Body->GetMaterialIndex(TEXT("Cloth"));
		if (Own->Dye > 0.f && CoatSlot != INDEX_NONE && Body->GetMaterial(CoatSlot) && Body->GetMaterial(CoatSlot)->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Coat))
			for (int32 Slot = 0; Slot < Wool->GetNumMaterials(); ++Slot)
				if (Wool->GetMaterialSlotNames()[Slot].ToString().StartsWith(TEXT("Dress")))
					if (UMaterialInstanceDynamic* M = Wool->CreateDynamicMaterialInstance(Slot)) M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Coat.R * Own->Dye, Coat.G * Own->Dye, Coat.B * Own->Dye, 1.f));
	}
	if (bTint)
		if (UMaterialInstanceDynamic* M = Body->CreateDynamicMaterialInstance(SkinSlot)) M->SetVectorParameterValue(TEXT("Tint"), Tint);
	// (part 12: and onto the face of one whose scenes colour him: Jorn is blue with cold until Arin has warmed his hands)
	if (bTone)
		for (int32 Slot = 0; Slot < Head->GetNumMaterials(); ++Slot)
			for (const TCHAR* Param : { TEXT("HeadTint"), TEXT("BodyTint") })
				if (FLinearColor Was; Head->GetMaterial(Slot) && Head->GetMaterial(Slot)->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Was))
					if (UMaterialInstanceDynamic* M = Head->CreateDynamicMaterialInstance(Slot)) M->SetVectorParameterValue(Param, FLinearColor(Was.R * Tint.R, Was.G * Tint.G, Was.B * Tint.B, Was.A));
	// (and onto the skin his clothes bring with them, the back of his neck and the Netman's hands: else a blue face on a warm neck)
	if (bTone && OwnWool)
		if (const int32 Neck = OwnWool->GetMaterialIndex(TEXT("Skin")); Neck != INDEX_NONE && OwnWool->GetMaterial(Neck))
			if (FLinearColor Was; OwnWool->GetMaterial(Neck)->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Was))
				if (UMaterialInstanceDynamic* M = OwnWool->CreateDynamicMaterialInstance(Neck)) M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Was.R * Tint.R, Was.G * Tint.G, Was.B * Tint.B, Was.A));
	// (Saska's hood was fitted to the old head: the new one's brow and eyes sit higher, so the hood's edge cut across her eyes;
	// it rides up and out a little round the new head)
	if (bSaskaShape)
		if (AActor* Owner = Body->GetOwner())
			for (UActorComponent* C : Owner->GetComponents())
				if (UStaticMeshComponent* Hood = Cast<UStaticMeshComponent>(C); Hood && (Hood->GetName() == TEXT("HeadHoodR11") || Hood->GetName() == TEXT("HeadHood")))
				{
					const FVector Up = Hood->GetRelativeRotation().Quaternion().RotateVector(FVector::UpVector);
					// (a child's head is big for his body: Pim's is 1.14 of hers, about the neck, and the hood goes with it)
					Hood->SetRelativeLocation(Hood->GetRelativeLocation() + Up * (CVarSaskaHoodUp.GetValueOnGameThread() + (bPim ? 1.1f : 0.f)));
					Hood->SetRelativeScale3D(Hood->GetRelativeScale3D() * CVarSaskaHoodScale.GetValueOnGameThread() * (bPim ? 1.14f : 1.f));
				}
	return Head;
}

void LG::TonePerson(USkeletalMeshComponent* OwnHead, const FLinearColor* Face, const FLinearColor* Clothes)
{
	if (!OwnHead) return;
	const auto Times = [](UMeshComponent* On, int32 Slot, const TCHAR* Param, const FLinearColor& K)
	{
		if (FLinearColor Was; On->GetMaterial(Slot) && On->GetMaterial(Slot)->GetVectorParameterValue(FHashedMaterialParameterInfo(Param), Was))
			if (UMaterialInstanceDynamic* M = On->CreateDynamicMaterialInstance(Slot)) M->SetVectorParameterValue(Param, FLinearColor(Was.R * K.R, Was.G * K.G, Was.B * K.B, Was.A));
	};
	// (the paint is multiplied by HeadTint: a warm tone warms a white face and takes the red of its lids back into the skin)
	if (Face)
		for (int32 Slot = 0; Slot < OwnHead->GetNumMaterials(); ++Slot) Times(OwnHead, Slot, TEXT("HeadTint"), *Face);
	// (each colour of the clothes the head brought, so that two who wear one head's scarf and shawl are two people; the skin
	// and the hair in them keep theirs)
	if (const AActor* Owner = Clothes ? OwnHead->GetOwner() : nullptr)
		for (UActorComponent* Part : Owner->GetComponents())
			if (USkeletalMeshComponent* Worn = Cast<USkeletalMeshComponent>(Part); Worn && Worn->GetName() == TEXT("OwnClothes"))
				for (int32 Slot = 0; Slot < Worn->GetNumMaterials(); ++Slot)
				{
					const TArray<FName> Names = Worn->GetMaterialSlotNames();
					const FString Name = Names.IsValidIndex(Slot) ? Names[Slot].ToString() : FString();
					if (Name != TEXT("Skin") && Name != TEXT("Locks")) Times(Worn, Slot, TEXT("Tint"), *Clothes);
				}
}

USkeletalMeshComponent* LG::AttachMetaFace(USkeletalMeshComponent* Body, const TCHAR* Key, bool bForce)
{
	if (!Body || (!bForce && CVarMetaFace.GetValueOnGameThread() == 0)) return nullptr;
	const FString Dir = FString::Printf(TEXT("/Game/Characters/Faces/%s/"), Key);
	USkeletalMesh* FaceMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%sSKM_%s_Face.SKM_%s_Face"), *Dir, Key, Key), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FaceMesh) return nullptr;
	AActor* Owner = Body->GetOwner();
	USkeletalMeshComponent* Face = NewObject<USkeletalMeshComponent>(Owner ? static_cast<UObject*>(Owner) : static_cast<UObject*>(Body), TEXT("MetaFace"));
	Face->ComponentTags.Add(TEXT("MetaFace"));
	Face->SetSkeletalMeshAsset(FaceMesh);
	Face->SetupAttachment(Body);
	Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Face->SetCastShadow(Body->CastShadow);
	Face->LightingChannels = Body->LightingChannels;
	Face->bUseAttachParentBound = true;
	Face->RegisterComponent();
	// (v7t: a head that has the long beard's chain runs a pose of its own, the body's copied bone for bone after
	// the body's is done each frame, with the chain hung on top; a follower's extra bones are drawn rigid, so it cannot
	// stay one. LGHeadAnimInstance.h. Every other head is a leader-pose follower, as before)
	if (FaceMesh->GetRefSkeleton().FindBoneIndex(TEXT("beard_01")) != INDEX_NONE)
	{
		Face->AddTickPrerequisiteComponent(Body);
		Face->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Face->bEnableUpdateRateOptimizations = false;
		Face->SetAnimInstanceClass(ULGHeadAnimInstance::StaticClass());
		if (ULGHeadAnimInstance* Pose = Cast<ULGHeadAnimInstance>(Face->GetAnimInstance())) Pose->Follow(Body);
		else Face->SetLeaderPoseComponent(Body);
	}
	else Face->SetLeaderPoseComponent(Body);
	// grooms (hair cards / meshes on phones): Groom_<Part> + Groom_<Part>_Binding pairs listed in the face folder
	// (only what is there is asked for. No face has a groom today, and each ask held the frame for a load that found
	// nothing, ten for every person who came into a scene)
	const auto There = [&Dir](const FString& Asset) { return FPackageName::DoesPackageExist(Dir + Asset); };
	for (const TCHAR* Part : { TEXT("Hair"), TEXT("Beard"), TEXT("Mustache"), TEXT("Eyebrows"), TEXT("Eyelashes") })
	{
		if (!There(FString(TEXT("Groom_")) + Part)) continue;
		UGroomAsset* G = LoadObject<UGroomAsset>(nullptr, *FString::Printf(TEXT("%sGroom_%s.Groom_%s"), *Dir, Part, Part), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!G) continue;
		UGroomComponent* GC = NewObject<UGroomComponent>(Face->GetOuter());
		GC->SetupAttachment(Face);
		GC->SetGroomAsset(G, LoadObject<UGroomBindingAsset>(nullptr, *FString::Printf(TEXT("%sGroom_%s_Binding.Groom_%s_Binding"), *Dir, Part, Part), nullptr, LOAD_NoWarn | LOAD_Quiet));
		GC->LightingChannels = Body->LightingChannels;
		GC->RegisterComponent();
	}
	// the body's own head goes: its hair cards hidden, the head masked out of the skin
	LG::ShowSlots(Body, { TEXT("Hair") }, false);
	if (UMaterialInterface* NoHead = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%sMI_%s_SkinNoHead.MI_%s_SkinNoHead"), *Dir, Key, Key), nullptr, LOAD_NoWarn | LOAD_Quiet))
		Body->SetMaterialByName(TEXT("Skin"), NoHead);
	// (a head that brings the body its own skin tone brings the chest and forearm patches theirs: MI_<Key>_Ember)
	if (There(FString::Printf(TEXT("MI_%s_Ember"), Key)))
		if (UMaterialInterface* Ember = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%sMI_%s_Ember.MI_%s_Ember"), *Dir, Key, Key), nullptr, LOAD_NoWarn | LOAD_Quiet))
			Body->SetMaterialByName(TEXT("Ember"), Ember);
	UE_LOG(LogLastGod, Log, TEXT("MetaFace: %s on %s"), Key, *GetNameSafe(Owner));
	return Face;
}

int32 LG::ShowSlots(USkeletalMeshComponent* Mesh, const TArray<FString>& Slots, bool bShow)
{
	const FSkeletalMeshRenderData* RD = Mesh ? Mesh->GetSkeletalMeshRenderData() : nullptr;
	if (!RD) return 0;
	const TArray<FName> Names = Mesh->GetMaterialSlotNames();
	int32 N = 0;
	for (int32 Lod = 0; Lod < RD->LODRenderData.Num(); ++Lod)
		for (int32 I = 0; I < RD->LODRenderData[Lod].RenderSections.Num(); ++I)
		{
			const int32 M = RD->LODRenderData[Lod].RenderSections[I].MaterialIndex;
			if (!Names.IsValidIndex(M) || !Slots.Contains(Names[M].ToString())) continue;
			Mesh->ShowMaterialSection(M, I, bShow, Lod);
			++N;
		}
	return N;
}

static TAutoConsoleVariable<int32> CVarForearmSkin(TEXT("lg.ForearmSkin"), 1, TEXT("the strip of skin the raider B and C bodies lack under the bracer is put on a villager's forearms; 0: as before, a hole"));

// (who wears a head of his own has a skin that cuts by the neck's picture, and that picture is black where the body has
// no skin, so it cut the strip away again. LGCore/LGForearmMask.h)
static TAutoConsoleVariable<int32> CVarForearmWhole(TEXT("lg.ForearmWhole"), 1, TEXT("the strip of skin on a villager's forearm is not cut by the picture that cuts the body's old head away; 0: as before, the strip in the body's skin material as it is"));

// the body's skin for the strip: the same, but with a picture that keeps everything where the body's cuts by one
static UMaterialInterface* LGForearmSkin(UMaterialInterface* Skin, UObject* Outer)
{
	UTexture* Cut = nullptr;
	if (!Skin || CVarForearmWhole.GetValueOnGameThread() == 0 || !Skin->GetTextureParameterValue(FHashedMaterialParameterInfo(UTF8_TO_TCHAR(LGCore::Forearm::MaskParam)), Cut)) return Skin;
	UTexture* Keep = LoadObject<UTexture>(nullptr, UTF8_TO_TCHAR(LGCore::Forearm::KeepMask), nullptr, LOAD_NoWarn | LOAD_Quiet);
	// (a tinted skin is an instance made at play: such a one cannot be another's parent, so its own parent and its values)
	UMaterialInstanceDynamic* Toned = Cast<UMaterialInstanceDynamic>(Skin);
	UMaterialInterface* Base = Toned ? Toned->Parent.Get() : Skin;
	UMaterialInstanceDynamic* Whole = Keep && Keep != Cut && Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
	if (!Whole)
	{
		if (Keep != Cut) UE_LOG(LogLastGod, Warning, TEXT("ForearmSkin: %s cuts by %s and nothing keeps the strip whole (%s)"), *GetNameSafe(Skin), *GetNameSafe(Cut), UTF8_TO_TCHAR(LGCore::Forearm::KeepMask));
		return Skin;
	}
	if (Toned) Whole->CopyParameterOverrides(Toned);
	Whole->SetTextureParameterValue(FName(UTF8_TO_TCHAR(LGCore::Forearm::MaskParam)), Keep);
	// (that picture is white in green too, and by its green the skin takes the neck's low shine: the strip is on the arm, so the body's)
	float BodyShine = 0.5f;
	if (Whole->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("BodySpecular")), BodyShine)) Whole->SetScalarParameterValue(TEXT("NeckSpecular"), BodyShine);
	return Whole;
}

int32 LG::CloseForearms(USkeletalMeshComponent* Body)
{
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	AActor* Owner = Body ? Body->GetOwner() : nullptr;
	if (!Asset || !Owner || CVarForearmSkin.GetValueOnGameThread() == 0) return 0;
	const int32 SkinSlot = Body->GetMaterialIndex(TEXT("Skin"));
	// (the old woman and the others whose own clothes cover everything: their skin is not drawn at all)
	if (SkinSlot == INDEX_NONE || !Body->GetMaterial(SkinSlot) || !Body->IsMaterialSectionShown(SkinSlot, 0)) return 0;
	for (UActorComponent* Part : Owner->GetComponents())
	{
		// (Saska, Pim, Jorn: sleeves of their own lie over it; and nobody gets it twice)
		if (Part && Part->GetName() == TEXT("OwnClothes")) return 0;
		if (Part && Part->GetName().StartsWith(TEXT("ForearmSkin_"))) return 0;
	}
	const FString MeshName = Asset->GetName();
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	int32 Made = 0;
	UMaterialInterface* StripSkin = nullptr;
	for (const LGCore::Forearm::Patch& P : LGCore::Forearm::Patches)
	{
		if (MeshName != UTF8_TO_TCHAR(P.Mesh)) continue;
		const FName Bone(UTF8_TO_TCHAR(P.Bone));
		const int32 I = Ref.FindBoneIndex(Bone);
		if (I == INDEX_NONE || Body->GetBoneIndex(Bone) == INDEX_NONE) continue;
		// (made about the bone's rest place, as the hood: only the bone's own turn is undone, LGUE3::AddHeadWrap)
		const FTransform BoneRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I);
		TArray<FVector> Places, Normals;
		TArray<FVector2D> Uv;
		TArray<int32> Tris;
		Places.Reserve(P.NumVerts); Normals.Reserve(P.NumVerts); Uv.Reserve(P.NumVerts); Tris.Reserve(P.NumTris * 3);
		for (int32 V = 0; V < P.NumVerts; ++V)
		{
			const LGCore::Forearm::Vert& At = P.Verts[V];
			Places.Add(FVector(At.X, At.Y, At.Z) - BoneRef.GetLocation());
			Normals.Add(FVector(At.NX, At.NY, At.NZ));
			Uv.Add(FVector2D(At.U, At.V));
		}
		for (int32 T = 0; T < P.NumTris * 3; ++T) Tris.Add(P.Tris[T]);
		// (the table is in the body's own space as it was imported: a body whose forearm bone lies elsewhere is not this body, and gets nothing
		// rather than a patch of skin in the air)
		FVector Middle = FVector::ZeroVector;
		for (const FVector& Place : Places) Middle += Place / FMath::Max(1, Places.Num());
		if (Middle.Size() > LGCore::Forearm::MaxFromBoneCm)
		{
			UE_LOG(LogLastGod, Warning, TEXT("ForearmSkin: %s has %s %.0f cm from the strip, not put on"), *MeshName, *Bone.ToString(), Middle.Size());
			continue;
		}
		UProceduralMeshComponent* Skin = NewObject<UProceduralMeshComponent>(Owner, *FString::Printf(TEXT("ForearmSkin_%s"), *Bone.ToString()));
		Skin->SetupAttachment(Body, Bone);
		Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Skin->bUseAsyncCooking = false;
		Skin->RegisterComponent();
		Skin->SetRelativeTransform(FTransform(BoneRef.GetRotation().Inverse()));
		Skin->CreateMeshSection(0, Places, Tris, Normals, Uv, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		if (!StripSkin) StripSkin = LGForearmSkin(Body->GetMaterial(SkinSlot), Owner);
		Skin->SetMaterial(0, StripSkin);
		Skin->LightingChannels = Body->LightingChannels;
		Skin->SetCastShadow(false);
		++Made;
	}
	if (Made > 0) UE_LOG(LogLastGod, Log, TEXT("ForearmSkin: %d on %s (%s)%s"), Made, *GetNameSafe(Owner), *MeshName, StripSkin != Body->GetMaterial(SkinSlot) ? TEXT(", not cut by the neck's picture") : TEXT(""));
	return Made;
}

namespace LGAnim
{
	namespace
	{
		TAutoConsoleVariable<int32> CVarSingleNode(TEXT("lg.AnimSingleNode"), 0,
			TEXT("1: play move clips in single-node mode (for an AnimBP without a DefaultSlot), 0: dynamic montages on DefaultSlot"));
		const FName Slot(TEXT("DefaultSlot"));

		// a move's v0.10 capture and its map from move time to clip time
		struct FWarp
		{
			FString Path, Mode;
			TArray<FVector2f> Keys;
			TWeakObjectPtr<UAnimSequenceBase> Seq;
		};

		struct FCache
		{
			bool bLoaded = false;
			TMap<FName, FWarp> Warps;
			TMap<FName, FString> Paths;
			TMap<FName, TWeakObjectPtr<UAnimMontage>> Montages;
			TSet<FName> NoMontage;
			TMap<FName, TWeakObjectPtr<UAnimSequenceBase>> Sequences;
			TSet<FName> NoClip; // (a pose's clip that is not in this build, asked for once: ClipFor)
			// the dynamic montage last started per mesh and key, so Stop and IsPlaying can find it
			TMap<TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>, TWeakObjectPtr<UAnimMontage>> Live;
		};

		FCache& Cache()
		{
			static FCache C;
			if (!C.bLoaded)
			{
				C.bLoaded = true;
				FString Text;
				// AnimMap.csv is written by the import steps; AnimMapExtra.csv (by hand) adds the directional hit
				// reactions and deaths, the chest reach, turns and stops
				// (AnimMapV06.csv, a hero body's own clips as "<key>@<body>", see BodyKey)
				for (const TCHAR* File : { TEXT("Data/AnimMap.csv"), TEXT("Data/AnimMapExtra.csv"), TEXT("Data/AnimMapV06.csv") })
					if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / File)))
					{
						const auto Rows = LGCore::ParseCsv(TCHAR_TO_UTF8(*Text));
						for (size_t N = 1; N < Rows.size(); ++N)
							if (Rows[N].size() >= 2) C.Paths.Add(FName(UTF8_TO_TCHAR(Rows[N][0].c_str())), UTF8_TO_TCHAR(Rows[N][1].c_str()));
					}
				if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/AnimWarp.csv"))))
				{
					const auto Rows = LGCore::ParseCsv(TCHAR_TO_UTF8(*Text));
					for (size_t N = 1; N < Rows.size(); ++N)
					{
						if (Rows[N].size() < 3) continue;
						FWarp W;
						W.Path = UTF8_TO_TCHAR(Rows[N][1].c_str());
						W.Mode = UTF8_TO_TCHAR(Rows[N][2].c_str());
						TArray<FString> Pairs;
						if (Rows[N].size() > 3) FString(UTF8_TO_TCHAR(Rows[N][3].c_str())).ParseIntoArray(Pairs, TEXT(";"));
						for (const FString& P : Pairs)
						{
							FString A, B;
							if (P.Split(TEXT(":"), &A, &B)) W.Keys.Add(FVector2f(FCString::Atof(*A), FCString::Atof(*B)));
						}
						C.Warps.Add(FName(UTF8_TO_TCHAR(Rows[N][0].c_str())), MoveTemp(W));
					}
				}
				UE_LOG(LogLastGod, Log, TEXT("AnimMap: %d clips, %d warped moves"), C.Paths.Num(), C.Warps.Num());
			}
			return C;
		}

		UAnimMontage* FindMontage(FName Key)
		{
			FCache& C = Cache();
			if (TWeakObjectPtr<UAnimMontage>* M = C.Montages.Find(Key))
				if (M->IsValid()) return M->Get();
			if (C.NoMontage.Contains(Key)) return nullptr;
			const FString K = Key.ToString();
			const FString Folder = K.StartsWith(TEXT("Foe_")) ? TEXT("/Game/Characters/Foes/Montages") : TEXT("/Game/Characters/Arin/Montages");
			const FString Pkg = FString::Printf(TEXT("%s/AM_%s"), *Folder, *K);
			UAnimMontage* M = FPackageName::DoesPackageExist(Pkg) ? LoadObject<UAnimMontage>(nullptr, *FString::Printf(TEXT("%s.AM_%s"), *Pkg, *K), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
			if (M) { M->AddToRoot(); C.Montages.Add(Key, M); } // kept loaded (a collected clip reloaded synchronously mid-fight)
			else C.NoMontage.Add(Key);
			return M;
		}

		UAnimSequenceBase* WarpSequence(FWarp& W)
		{
			if (!W.Seq.IsValid()) { W.Seq = LoadObject<UAnimSequenceBase>(nullptr, *W.Path, nullptr, LOAD_NoWarn | LOAD_Quiet); if (W.Seq.IsValid()) W.Seq->AddToRoot(); }
			return W.Seq.Get();
		}

		// where in its clip a move stands: warped to the move's own times, the cyclone's loop, the plunge held until he lands; spin_rise plays straight over the move
		float ClipTime(const FWarp& W, float T, float Total, float Rel, float Land, float Dur)
		{
			if (W.Mode == TEXT("warp") && W.Keys.Num() >= 2)
			{
				int32 K = 1;
				while (K < W.Keys.Num() - 1 && T > W.Keys[K].X) ++K;
				const FVector2f A = W.Keys[K - 1], B = W.Keys[K];
				const float F = FMath::Clamp((T - A.X) / FMath::Max(1e-4f, B.X - A.X), 0.f, 1.f);
				return FMath::Min(Dur, A.Y + (B.Y - A.Y) * F);
			}
			// release AIR-06: the airborne pose by vertical speed (T = Vz in m/s)
			if (W.Mode == TEXT("air")) return Dur * FMath::Clamp(0.5f - T / 17.5f, 0.f, 0.98f);
			if (W.Mode == TEXT("cyclone"))
			{
				if (Rel >= 0.f && T >= Rel) return FMath::Min(Dur, 1.2f + (T - Rel) / 0.34f * (Dur - 1.2f));
				return T < 0.35f ? T : 0.35f + FMath::Fmod(T - 0.35f, 0.85f);
			}
			if (W.Mode == TEXT("plunge"))
			{
				const float Key = 0.3667f; // touchdown in the plunge capture
				if (Land < 0.f) return FMath::Min(Key - 0.12f, T * (Key - 0.12f) / 0.4f);
				return FMath::Min(Dur, Key - 0.05f + (T - Land) * (Dur - Key) / 0.6f);
			}
			if (W.Mode == TEXT("starfall"))
			{
				if (Land < 0.f) return T < 0.16f ? 0.55f + T / 0.16f * 0.5f : FMath::Min(1.16f, 1.05f + (T - 0.16f) * 0.12f);
				const float D = T - Land;
				return FMath::Min(2.2f, D < 0.05f ? 1.16f + D / 0.05f * 0.11f : 1.27f + (D - 0.05f) / 0.55f * 0.9f);
			}
			return FMath::Min(Dur, T / FMath::Max(0.05f, Total) * Dur);
		}

		// a struck foe eases out of its reaction (loops 39-40: "the foe snaps back to idle one frame after the hit")
		// and back into its guard; a death holds its last frame instead of blending back to the standing locomotion
		void Blends(FName Key, float& In, float& Out)
		{
			const FString K = Key.ToString();
			In = 0.06f;
			Out = 0.14f;
			if (K == TEXT("Foe_Ready")) { In = 0.35f; Out = 0.3f; }
			else if (K.StartsWith(TEXT("Foe_Hit"))) { In = 0.05f; Out = 0.45f; }
			else if (K.StartsWith(TEXT("Foe_Death"))) { In = 0.08f; Out = 0.3f; }
			// v3, the Warden's finisher: the strain loops cross-fade as the taps raise him a level; a beat's clip
			// takes over from the loop under it quickly; the catch comes in fast from whatever the fight was doing
			else if (K.StartsWith(TEXT("FinA_")) || K.StartsWith(TEXT("FinV_")))
			{
				const bool bLoopKey = LGAnim::IsFinisherLoop(Key);
				In = K.EndsWith(TEXT("_Catch")) ? 0.12f : bLoopKey ? 0.22f : 0.1f;
				Out = 0.25f;
			}
			// the hammer's own blows. A queued one now cuts in on the
			// last one's recovery (the fight's string and Veyr's beatdown alike), so it takes over from a body still in the
			// follow-through: 0.1 s, not the 0.06 that snapped it there
			else if (K == TEXT("HM1b") || K == TEXT("HM2b") || K == TEXT("HM3b")) In = 0.1f;
			// show-1219 r6: the drake fight's get-up, climb and seat come in and go out slowly (a knight lying, then standing two frames on)
			else if (K.StartsWith(TEXT("dk_"))) { In = K == TEXT("dk_run") ? 0.1f : 0.2f; Out = 0.3f; }   // (the run up to it is over in a quarter of a second)
			// 1.0.49, Arin's way up onto the drake (Characters/Anims/Drakearin): each clip begins on the frame the last one ends
			// on, so it takes over at once; only the throw and the hand on its brow come out of whatever he was doing
			else if (K.StartsWith(TEXT("ar_"))) { In = K == TEXT("ar_blade_up") || K == TEXT("ar_brow_hand") ? 0.12f : K == TEXT("ar_ride_strike") ? 0.1f : 0.03f; Out = 0.15f; }
		}

		// Whether a clip ends where it begins: its last frame against its first, every bone but the root and the IK ones,
		// within 1.5 degrees and half a centimetre. Looked at once for each clip. (Measured the stance's capture 0;
		// the hero bodies' idles 0.5 degrees Ashblade, 1.2 Ashguard, 0.4 Ashmaid, 0.1 Briar, 0 Drowned; the Ashhound's 4.0
		// on an arm and the Hollow's 129 on a foot do not close)
		bool Closes(const UAnimSequenceBase* Base)
		{
			static TMap<TWeakObjectPtr<const UAnimSequenceBase>, bool> Known;
			if (const bool* Found = Known.Find(Base)) return *Found;
			bool bCloses = false;
			const UAnimSequence* Clip = Cast<UAnimSequence>(Base);
			if (const USkeleton* Sk = Clip ? Clip->GetSkeleton() : nullptr)
			{
				const FReferenceSkeleton& Ref = Sk->GetReferenceSkeleton();
				const double End = Clip->GetPlayLength();
				double Turn = 0.0, Move = 0.0;
				for (int32 I = 1; I < Ref.GetNum(); ++I)
				{
					if (Ref.GetBoneName(I).ToString().StartsWith(TEXT("ik_"), ESearchCase::IgnoreCase)) continue;
					FTransform First, Last;
					Clip->GetBoneTransform(First, FSkeletonPoseBoneIndex(I), FAnimExtractContext(0.0), false);
					Clip->GetBoneTransform(Last, FSkeletonPoseBoneIndex(I), FAnimExtractContext(End), false);
					Turn = FMath::Max(Turn, FMath::RadiansToDegrees(First.GetRotation().AngularDistance(Last.GetRotation())));
					Move = FMath::Max(Move, FVector::Dist(First.GetLocation(), Last.GetLocation()));
				}
				bCloses = Ref.GetNum() > 1 && End > 0.0 && Turn <= 1.5 && Move <= 0.5;
				UE_LOG(LogLastGod, Log, TEXT("Anim: %s last frame against first: %.2f degrees, %.2f cm: %s"), *Clip->GetName(), Turn, Move, bCloses ? TEXT("loops") : TEXT("does not loop"));
			}
			Known.Add(Base, bCloses);
			return bCloses;
		}

		UAnimMontage* PlayDynamic(UAnimInstance* Anim, UAnimSequenceBase* Seq, FName Key, float Rate, float StartAt, float BlendIn = -1.f)
		{
			float In, Out;
			Blends(Key, In, Out);
			if (BlendIn >= 0.f) In = BlendIn;
			// Ride until released. Keep the saddle across the loop seam without
			// blending into the standing idle or restarting the montage.
			if (Key == TEXT("db_ride"))
				return Anim->PlaySlotAnimationAsDynamicMontage(Seq, Slot, 0.16f, Out, Rate, 2000, -1.f, StartAt);
			// Fold into the landing over the descent, finishing just before touchdown.
			if (Key == TEXT("jump_land_hard") && LGAnim::IsPlaying(Cast<ACharacter>(Anim->GetOwningActor()), TEXT("db_ride")))
				In = 0.33f;
			// A guard can catch Arin while he is still compressed into the
			// dismount landing. Keep the hit and stagger immediate, but carry
			// that crouch into the flinch instead of snapping upright in 60 ms.
			if ((Key == TEXT("hit") || Key.ToString().StartsWith(TEXT("hit_"))) &&
				LGAnim::IsActive(Cast<ACharacter>(Anim->GetOwningActor()), TEXT("jump_land_hard")))
				In = FMath::Max(In, 0.22f);
			// (Arin's ready stance loops inside one montage. The capture is a loop, its last frame is its first; played once and
			// started again it blended out to the idle and back every 2 s, and his head snapped.)
			static const TAutoConsoleVariable<int32> CVarReadyLoop(TEXT("lg.ReadyLoop"), 1, TEXT("Arin's and the foes' weapon-ready stance loops inside one montage where its clip ends as it begins (0 = one pass, started again when it has ended: for a before and after)"));
			// (and the foes' the same way, the mannequin's capture and a hero body's own idle alike, wherever the clip
			// ends where it begins. One that does not, the Hollow's and the Ashhound's, is still played once and
			// started again through its soft blend, 0.3 s out and 0.35 s in: a loop of it would jump every pass)
			// (Arin's only. A raider held back by the practice does not play it at all. lg.FoeReadyLoop 1 = build 147,
			// for a before and after)
			static const TAutoConsoleVariable<int32> CVarFoeReadyLoop(TEXT("lg.FoeReadyLoop"), 0, TEXT("The foes' ready stance loops inside its montage as Arin's does (1 = build 147; 0 = one pass, as in 1.0.38)"));
			const bool bStance = (Key == FName(TEXT("ready")) || (Key == FName(TEXT("Foe_Ready")) && CVarFoeReadyLoop.GetValueOnGameThread() != 0)) && Seq;
			// (and the drake knight's saddle, dive and guard loops, authored to close: one montage, no seam every 2 s)
			const bool bRiderLoop = Key == TEXT("dk_ride") || Key == TEXT("dk_run") || Key == TEXT("kn_ride_loop") || Key == TEXT("kn_ride_dive") || Key == TEXT("kn_guard_loop") || Key == TEXT("ar_ride_loop") || Key == TEXT("ar_walk_in") || Key == TEXT("ar_neck_run");
			const int32 Loops = bRiderLoop || (bStance && CVarReadyLoop.GetValueOnGameThread() != 0 && Closes(Seq)) || LGAnim::IsFinisherLoop(Key) ? 2000 : 1;
			UAnimMontage* M = Anim->PlaySlotAnimationAsDynamicMontage(Seq, Slot, In, Out, Rate, Loops, -1.f, StartAt);
			// (v3: Veyr thrown by the finisher's blow lies as the clip leaves him until his death keeps the pose)
			// (and every clip of the scene holds its last frame until the next takes over: a beat that let go by itself
			// faded both bodies toward their idles for a quarter of a second before the next clip, a pop at every join)
			// (the flag that counts is the playing instance's: it copies the montage's when the play starts, so setting the
			// montage's afterwards, as 1.0.42 v2 did for the thrown body, changed nothing)
			if (M && (Key.ToString().StartsWith(TEXT("Foe_Death")) || Key.ToString().StartsWith(TEXT("FinV_")) || Key.ToString().StartsWith(TEXT("FinA_"))))
			{
				M->bEnableAutoBlendOut = false;
				if (FAnimMontageInstance* Live = Anim->GetActiveInstanceForMontage(M)) Live->bEnableAutoBlendOut = false;
			}
			return M;
		}

		// the body a hero mesh is (/Game/Characters/V06/<Body>/SKM_<Body>: its own skeleton, so the mannequin's clips
		// cannot play on it), or empty
		FString HeroBody(const USkeletalMeshComponent* Mesh)
		{
			const USkeletalMesh* M = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
			if (!M || !M->GetPathName().StartsWith(TEXT("/Game/Characters/V06/"))) return FString();
			FString N = M->GetName();
			N.RemoveFromStart(TEXT("SKM_"));
			// SKM_Mardun is SKM_Drowned's copy with his own materials and face: the same clips
			if (N == TEXT("Mardun")) N = TEXT("Drowned");
			return N;
		}

		UAnimSequenceBase* FindSequence(FName Key)
		{
			FCache& C = Cache();
			if (TWeakObjectPtr<UAnimSequenceBase>* S = C.Sequences.Find(Key))
				if (S->IsValid()) return S->Get();
			const FString* Path = C.Paths.Find(Key);
			if (!Path) return nullptr;
			UAnimSequenceBase* S = LoadObject<UAnimSequenceBase>(nullptr, **Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (S) { S->AddToRoot(); C.Sequences.Add(Key, S); }
			return S;
		}

		// a pose's or a swing's clip, or null. FindSequence tries to load a missing file again each time it is asked,
		// and such a try holds the frame a foe asks for these in the middle of a fight, so the package store is asked
		// first, and what it does not have is remembered
		UAnimSequenceBase* ClipFor(const USkeletalMeshComponent* Mesh, FName Key)
		{
			FCache& C = Cache();
			const FString Body = HeroBody(Mesh);
			const FName Own = Body.IsEmpty() ? Key : FName(*FString::Printf(TEXT("%s@%s"), *Key.ToString(), *Body));
			if (const TWeakObjectPtr<UAnimSequenceBase>* Known = C.Sequences.Find(Own); Known && Known->IsValid()) return Known->Get();
			if (C.NoClip.Contains(Own)) return nullptr;
			const FString* Path = C.Paths.Find(Own);
			UAnimSequenceBase* Clip = Path && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(*Path)) ? FindSequence(Own) : nullptr;
			if (!Clip)
			{
				C.NoClip.Add(Own);
				UE_LOG(LogLastGod, Log, TEXT("Anim: %s is not in this build (%s): he plays as he did before"), *Own.ToString(), Path ? **Path : TEXT("no row"));
			}
			return Clip;
		}

		// Key's montage on this body while it has the body (not while it fades out), and the instance that plays it
		UAnimMontage* LiveOf(USkeletalMeshComponent* Mesh, FName Key)
		{
			UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
			const TWeakObjectPtr<UAnimMontage>* Live = Anim ? Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)) : nullptr;
			return Live && Live->IsValid() && Anim->Montage_IsActive(Live->Get()) ? Live->Get() : nullptr;
		}
	}

	int32 NumMapped()
	{
		return Cache().Paths.Num();
	}

	bool ClipCloses(const FString& Path)
	{
		return Closes(LoadObject<UAnimSequenceBase>(nullptr, *Path));
	}

	bool HasWarp(FName Key)
	{
		return Cache().Warps.Contains(Key);
	}

	void Drive(ACharacter* Who, FName Key, float MoveTime, float Total, float ReleasedAt, float LandT)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		FCache& C = Cache();
		FWarp* W = C.Warps.Find(Key);
		if (!Anim || !W) return;
		TWeakObjectPtr<UAnimMontage>* Live = C.Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key));
		UAnimSequenceBase* Seq = WarpSequence(*W);
		if (!Live || !Live->IsValid() || !Seq) return;
		Anim->Montage_SetPosition(Live->Get(), ClipTime(*W, MoveTime, Total, ReleasedAt, LandT, Seq->GetPlayLength()));
	}

	bool IsFinisherLoop(FName Key)
	{
		static const FName Loops[] = { TEXT("FinA_StrL"), TEXT("FinA_StrM"), TEXT("FinA_StrH"), TEXT("FinA_Tug"), TEXT("FinA_Ready"),
			TEXT("FinV_StrL"), TEXT("FinV_StrM"), TEXT("FinV_StrH"), TEXT("FinV_Tug"), TEXT("FinV_Reel") };
		for (const FName& L : Loops) if (Key == L) return true;
		return false;
	}

	float Play(ACharacter* Who, FName Key, float Length, float StartAt, float BlendIn)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		if (!Mesh) return 0.f;
#if !UE_BUILD_SHIPPING
		// QA (-devAnimLog): every clip the player's body is told to play
		static const bool bAnimLog = FParse::Param(LGLaunch::Line(), TEXT("devAnimLog")), bAnimLogAll = FParse::Param(LGLaunch::Line(), TEXT("devAnimLogAll"));
		if (bAnimLogAll && !Who->IsPlayerControlled())
			UE_LOG(LogLastGod, Log, TEXT("AnimLog: %.2f s: %s plays %s for %.2f s"), Who->GetWorld() ? Who->GetWorld()->GetTimeSeconds() : 0.0, *Who->GetName(), *Key.ToString(), Length);
		if ((bAnimLog || bAnimLogAll) && Who->IsPlayerControlled())
			UE_LOG(LogLastGod, Log, TEXT("AnimLog: %.2f s: play %s for %.2f s from %.2f"), Who->GetWorld() ? Who->GetWorld()->GetTimeSeconds() : 0.0, *Key.ToString(), Length, StartAt);
#endif
		UAnimInstance* Anim = Mesh->GetAnimInstance();
		// a hero body plays its own hand-keyed clip for the key ("Foe_Strike@Brute" in AnimMapV06.csv), or nothing
		if (const FString Body = HeroBody(Mesh); !Body.IsEmpty())
		{
			const FName Own(*FString::Printf(TEXT("%s@%s"), *Key.ToString(), *Body));
			UAnimSequenceBase* Seq = Anim && Cache().Paths.Contains(Own) ? FindSequence(Own) : nullptr;
			if (!Seq) return 0.f;
			// (a hero body's idle under the foes' stance key plays at its own length. The key asks for 2.4 s, which
			// is the mannequin's 1.67 s capture slowed; the hero bodies' idles are 7 to 30 s long, and over 2.4 s the
			// Ashmaid's ran at 4.7 times its speed, the Ashguard's at 12.5. lg.FoeIdleOwnPace 0 = as it was)
			static const TAutoConsoleVariable<int32> CVarFoeIdleOwnPace(TEXT("lg.FoeIdleOwnPace"), 1, TEXT("A hero body's own idle under the foes' ready-stance key plays at its own length (0 = squeezed into the 2.4 s the key asks for)"));
			const bool bOwnPace = Key == FName(TEXT("Foe_Ready")) && CVarFoeIdleOwnPace.GetValueOnGameThread() != 0;
			const float Rate = bOwnPace ? 1.f : Seq->GetPlayLength() / FMath::Max(0.1f, Length);
			UAnimMontage* Dynamic = PlayDynamic(Anim, Seq, Key, Rate, StartAt * Rate);
			Cache().Live.Add(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key), Dynamic);
			return Dynamic ? Rate : 0.f;
		}
		// a warped move: its capture, paused, positioned by Drive() every tick from here on
		if (FWarp* W = Cache().Warps.Find(Key); W && Anim)
			if (UAnimSequenceBase* WS = WarpSequence(*W))
			{
				const float At = ClipTime(*W, StartAt, Length, -1.f, -1.f, WS->GetPlayLength());
				if (UAnimMontage* Driven = Anim->PlaySlotAnimationAsDynamicMontage(WS, Slot, 0.06f, 0.15f, 1.f, 1, -1.f, At))
				{
					Anim->Montage_Pause(Driven);
					Cache().Live.Add(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key), Driven);
					return 1.f;
				}
			}
		// the AnimMap sequence (captures for the actions and the foes) before the older AM_ montages
		if (Cache().Paths.Contains(Key) && Anim && CVarSingleNode.GetValueOnGameThread() == 0)
			if (UAnimSequenceBase* Seq = FindSequence(Key))
			{
				const float Rate = Seq->GetPlayLength() / FMath::Max(0.1f, Length);
				UAnimMontage* Dynamic = PlayDynamic(Anim, Seq, Key, Rate, StartAt * Rate, BlendIn);
				Cache().Live.Add(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key), Dynamic);
				if (Dynamic) return Rate;
			}
		if (UAnimMontage* Montage = FindMontage(Key))
		{
			const float Rate = Montage->GetPlayLength() / FMath::Max(0.1f, Length);
			if (Anim && Anim->Montage_Play(Montage, Rate) > 0.f)
			{
				if (StartAt > 0.f) Anim->Montage_SetPosition(Montage, StartAt * Rate);
				return Rate;
			}
		}
		UAnimSequenceBase* Seq = FindSequence(Key);
		if (!Seq) return 0.f;
		const float Rate = Seq->GetPlayLength() / FMath::Max(0.1f, Length);
		if (CVarSingleNode.GetValueOnGameThread() != 0 || !Anim)
		{
			// no slot to play into: the clip drives the body alone, then the AnimBP takes over again
			TSubclassOf<UAnimInstance> Class = Mesh->GetAnimClass();
			Mesh->PlayAnimation(Seq, false);
			Mesh->SetPlayRate(Rate);
			if (StartAt > 0.f) Mesh->SetPosition(StartAt * Rate, false);
			if (UWorld* World = Who->GetWorld())
			{
				FTimerHandle Handle;
				TWeakObjectPtr<USkeletalMeshComponent> Weak(Mesh);
				World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Class]()
				{
					if (USkeletalMeshComponent* M = Weak.Get())
						if (M->GetAnimationMode() == EAnimationMode::AnimationSingleNode && Class)
						{
							M->SetAnimationMode(EAnimationMode::AnimationBlueprint);
							M->SetAnimInstanceClass(Class);
						}
				}), FMath::Max(0.05f, Length - StartAt), false);
			}
			return Rate;
		}
		UAnimMontage* Dynamic = PlayDynamic(Anim, Seq, Key, Rate, StartAt * Rate, BlendIn);
		Cache().Live.Add(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key), Dynamic);
		return Dynamic ? Rate : 0.f;
	}

	bool HasHeroBody(ACharacter* Who)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		return Mesh && !HeroBody(Mesh).IsEmpty();
	}

	bool DeathEndsUpright(ACharacter* Who)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		const FString Body = Mesh ? HeroBody(Mesh) : FString();
		return !Body.IsEmpty() && Cache().Paths.Contains(FName(*FString::Printf(TEXT("Foe_DeathUpright@%s"), *Body)));
	}

	FString LastDeathClip(const ACharacter* Who)
	{
		const USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		const UAnimSingleNodeInstance* Single = Mesh ? Cast<UAnimSingleNodeInstance>(Mesh->GetAnimInstance()) : nullptr;
		const UAnimationAsset* Asset = Single ? Single->GetAnimationAsset() : nullptr;
		return Asset ? Asset->GetName() : FString();
	}

	float PlayDeath(ACharacter* Who, FName Key, float Length, bool bRealDeathsFirst)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		const USkeleton* Skel = Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
		if (!Skel) return 0.f;
		const FString Body = HeroBody(Mesh);
		TArray<FName> Keys;
		// (a plain body's front death, MM_Death_Back_01, also left it bent at 1.2 m in the package: its blows from the
		// front fall to one side instead, MM_Death_Left_01 / Right_01, which lay every plain body flat in the deaths QA)
		const bool bSkipKnock = bRealDeathsFirst && Body.IsEmpty();
		const TCHAR* Side = Who->GetUniqueID() % 2 ? TEXT("Foe_Death_Left") : TEXT("Foe_Death_Right");
		const FString First = bSkipKnock && (Key == FName(TEXT("Foe_Death")) || Key == FName(TEXT("Foe_Death_Front"))) ? FString(Side) : Key.ToString();
		const FString Names[] = { First, bSkipKnock ? Side : TEXT("Foe_Death"), TEXT("Foe_Death_Front"), TEXT("Foe_Death_Left"), TEXT("Foe_Death_Right"), TEXT("Foe_Death") };
		for (const FString& K : Names)
			Keys.AddUnique(Body.IsEmpty() ? FName(*K) : FName(*FString::Printf(TEXT("%s@%s"), *K, *Body)));
		for (const FName& K : Keys)
		{
			UAnimSequenceBase* Seq = Cache().Paths.Contains(K) ? FindSequence(K) : nullptr;
			const USkeleton* SeqSkel = Seq ? Seq->GetSkeleton() : nullptr;
			// (a mannequin-kind body took the Manny clip as "compatible" in the packaged game and stood through it,
			// head at 161 of 133 cm: only a hero body's own @Body clip may be merely compatible; the rest need the same skeleton)
			if (!SeqSkel || (SeqSkel != Skel && (Body.IsEmpty() || !SeqSkel->IsCompatibleMesh(Mesh->GetSkeletalMeshAsset())))) continue; // (IsCompatibleForEditor is editor-only)
			const float Rate = FMath::Clamp(Seq->GetPlayLength() / FMath::Max(0.1f, Length), 0.7f, 1.5f);
			if (UAnimInstance* Anim = Mesh->GetAnimInstance()) Anim->StopAllMontages(0.f);
			Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			Mesh->PlayAnimation(Seq, false);
			Mesh->SetPlayRate(Rate);
			UE_LOG(LogLastGod, Log, TEXT("%s dies on %s"), *Who->GetName(), *Seq->GetName());
			return Seq->GetPlayLength() / Rate;
		}
		UE_LOG(LogLastGod, Log, TEXT("%s: no death clip fits its body (%s)"), *Who->GetName(), *Skel->GetName());
		return 0.f;
	}

	float PlayDeathBack(ACharacter* Who, FName Key, float Length)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		const USkeleton* Skel = Mesh && Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
		UAnimSequenceBase* Seq = Skel && Cache().Paths.Contains(Key) ? FindSequence(Key) : nullptr;
		const USkeleton* SeqSkel = Seq ? Seq->GetSkeleton() : nullptr;
		if (!SeqSkel || (SeqSkel != Skel && !SeqSkel->IsCompatibleMesh(Mesh->GetSkeletalMeshAsset())) || Seq->GetPlayLength() < 0.1f) return 0.f;
		Length = FMath::Max(0.2f, Length);
		if (UAnimInstance* Anim = Mesh->GetAnimInstance()) Anim->StopAllMontages(0.f);
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mesh->PlayAnimation(Seq, false);
		Mesh->SetPosition(Seq->GetPlayLength(), false);
		Mesh->SetPlayRate(-Seq->GetPlayLength() / Length);
		UE_LOG(LogLastGod, Log, TEXT("%s dies on %s played backwards, %.2f s"), *Who->GetName(), *Seq->GetName(), Length);
		return Length;
	}

	void Stop(ACharacter* Who, FName Key, float BlendOut)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return;
		if (UAnimMontage* M = FindMontage(Key)) Anim->Montage_Stop(BlendOut, M);
		if (TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)))
			if (Live->IsValid()) Anim->Montage_Stop(BlendOut, Live->Get());
	}

	bool IsPlaying(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return false;
		if (UAnimMontage* M = FindMontage(Key))
			if (Anim->Montage_IsPlaying(M)) return true;
		if (TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)))
			return Live->IsValid() && Anim->Montage_IsPlaying(Live->Get());
		return false;
	}

	bool Freeze(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return false;
		UAnimMontage* M = nullptr;
		if (UAnimMontage* Own = FindMontage(Key); Own && Anim->Montage_IsPlaying(Own)) M = Own;
		else if (TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)); Live && Live->IsValid() && Anim->Montage_IsPlaying(Live->Get())) M = Live->Get();
		if (!M || Anim->Montage_GetPlayRate(M) == 0.f) return false;
		Anim->Montage_SetPlayRate(M, 0.f);
		return true;
	}

	bool Pose(ACharacter* Who, FName Key, float Share)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return false;
		UAnimMontage* M = nullptr;
		if (UAnimMontage* Own = FindMontage(Key); Own && Anim->Montage_IsActive(Own)) M = Own;
		else if (TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)); Live && Live->IsValid() && Anim->Montage_IsActive(Live->Get())) M = Live->Get();
		if (!M) return false;
		Anim->Montage_SetPlayRate(M, 0.f);
		Anim->Montage_SetPosition(M, FMath::Clamp(Share, 0.f, 1.f) * M->GetPlayLength());
		return true;
	}

	bool IsActive(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return false;
		if (TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key)))
			return Live->IsValid() && Anim->Montage_IsActive(Live->Get());
		return false;
	}

	float Progress(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		const auto* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key));
		if (!Anim || !Live || !Live->IsValid() || !Anim->Montage_IsActive(Live->Get())) return -1.f;
		return Anim->Montage_GetPosition(Live->Get()) / FMath::Max(0.001f, Live->Get()->GetPlayLength());
	}

	bool HoldEnd(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim) return false;
		TWeakObjectPtr<UAnimMontage>* Live = Cache().Live.Find(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key));
		if (!Live || !Live->IsValid()) return false;
		// (the playing instance's flag is the one that counts: it copies the montage's when the play starts, PlayDynamic)
		UAnimMontage* M = Live->Get();
		M->bEnableAutoBlendOut = false;
		FAnimMontageInstance* Inst = Anim->GetActiveInstanceForMontage(M);
		if (!Inst) return false;
		Inst->bEnableAutoBlendOut = false;
		return true;
	}

	bool Has(ACharacter* Who, FName Key)
	{
		const USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		return Mesh && CVarSingleNode.GetValueOnGameThread() == 0 && ClipFor(Mesh, Key);
	}

	bool PlayFrom(ACharacter* Who, FName Key, float From, float Rate, float BlendIn, bool bByHand)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		if (!Anim || CVarSingleNode.GetValueOnGameThread() != 0) return false; // (no slot to play into)
		UAnimSequenceBase* Clip = ClipFor(Mesh, Key);
		if (!Clip) return false;
		// (a hair short of the end: a montage started on its last frame is over before it has been seen)
		const float At = FMath::Clamp(From, 0.f, FMath::Max(0.f, Clip->GetPlayLength() - 0.01f));
		UAnimMontage* M = Anim->PlaySlotAnimationAsDynamicMontage(Clip, Slot, FMath::Max(0.f, BlendIn), 0.14f, bByHand ? 1.f : FMath::Max(0.01f, Rate), 1, -1.f, At);
		if (!M) return false;
		Cache().Live.Add(TPair<TWeakObjectPtr<USkeletalMeshComponent>, FName>(Mesh, Key), M);
		if (bByHand)
		{
			// (the playing instance's flag is the one that counts, PlayDynamic; its weight comes in while it stands paused)
			M->bEnableAutoBlendOut = false;
			if (FAnimMontageInstance* Inst = Anim->GetActiveInstanceForMontage(M)) Inst->bEnableAutoBlendOut = false;
			Anim->Montage_Pause(M);
		}
		return true;
	}

	bool Seek(ACharacter* Who, FName Key, float At)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimMontage* M = LiveOf(Mesh, Key);
		if (!M) return false;
		Mesh->GetAnimInstance()->Montage_SetPosition(M, FMath::Clamp(At, 0.f, M->GetPlayLength()));
		return true;
	}

	bool SetRate(ACharacter* Who, FName Key, float Rate)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimMontage* M = LiveOf(Mesh, Key);
		if (!M) return false;
		Mesh->GetAnimInstance()->Montage_SetPlayRate(M, FMath::Max(0.01f, Rate));
		return true;
	}

	float Position(ACharacter* Who, FName Key)
	{
		USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		UAnimMontage* M = LiveOf(Mesh, Key);
		return M ? Mesh->GetAnimInstance()->Montage_GetPosition(M) : -1.f;
	}

	bool Busy(ACharacter* Who)
	{
		const USkeletalMeshComponent* Mesh = Who ? Who->GetMesh() : nullptr;
		const UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
		return Anim && Anim->GetCurrentActiveMontage() != nullptr;
	}

	FString BodyName(const ACharacter* Who)
	{
		return HeroBody(Who ? Who->GetMesh() : nullptr);
	}
}
