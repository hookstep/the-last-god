// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGBuildAnimBPCommandlet.h"

#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_MotionMatching.h"
#include "AnimGraphNode_PoseSearchHistoryCollector.h"
#include "AnimGraphNode_RetargetPoseFromMesh.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_Slot.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimBlueprintFactory.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LGMotion.h"
#include "Misc/PackageName.h"
#include "Retargeter/IKRetargeter.h"
#include "Rig/IKRigDefinition.h"
#include "ReferenceSkeleton.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLGAnimBP, Log, All);

namespace
{
	const TCHAR* DriverPackage = TEXT("/Game/Characters/Mannequins/Anims/ABP_LGDriver");
	const TCHAR* DriverMesh = TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin");
	const TCHAR* Retargeter = TEXT("/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin.RTG_UEFN_to_UE5_Mannequin");
	const TCHAR* FallbackDb = TEXT("/Game/Characters/UEFN_Mannequin/Animations/MotionMatchingData/Databases/Dense/PSD_Dense_Stand_Idles.PSD_Dense_Stand_Idles");
	const TCHAR* Bodies[] = { TEXT("/Game/Characters/Mannequins/Anims/ABP_LastGodArin"), TEXT("/Game/Characters/Mannequins/Anims/ABP_LastGodFoe") };

	UEdGraph* AnimGraphOf(UAnimBlueprint* BP)
	{
		for (UEdGraph* G : BP->FunctionGraphs)
			if (G && G->GetFName() == UEdGraphSchema_K2::GN_AnimGraph) return G;
		return nullptr;
	}

	// the anim node struct inside a graph node ("Node"), by reflection: most of its settings are not public
	bool SetNodeProp(UAnimGraphNode_Base* GN, const TCHAR* Name, const TCHAR* Value)
	{
		FStructProperty* SP = CastField<FStructProperty>(GN->GetClass()->FindPropertyByName(TEXT("Node")));
		FProperty* P = SP ? SP->Struct->FindPropertyByName(Name) : nullptr;
		if (!P)
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("%s has no %s"), *GN->GetClass()->GetName(), Name);
			return false;
		}
		const bool bOk = P->ImportText_InContainer(Value, SP->ContainerPtrToValuePtr<void>(GN), GN, PPF_None) != nullptr;
		if (!bOk) UE_LOG(LogLGAnimBP, Error, TEXT("%s.%s: could not set %s"), *GN->GetClass()->GetName(), Name, Value);
		return bOk;
	}

	UEdGraphPin* Pin(UEdGraphNode* N, const TCHAR* Name, EEdGraphPinDirection Dir)
	{
		for (UEdGraphPin* P : N->Pins)
			if (P->Direction == Dir && P->PinName == FName(Name)) return P;
		FString Have;
		for (UEdGraphPin* P : N->Pins) Have += FString::Printf(TEXT(" %s(%s)"), *P->PinName.ToString(), P->Direction == EGPD_Input ? TEXT("in") : TEXT("out"));
		UE_LOG(LogLGAnimBP, Error, TEXT("%s: no %s pin %s; pins:%s"), *N->GetClass()->GetName(), Dir == EGPD_Input ? TEXT("input") : TEXT("output"), Name, *Have);
		return nullptr;
	}

	bool Link(UEdGraph* G, UEdGraphPin* Out, UEdGraphPin* In)
	{
		if (!Out || !In) return false;
		In->BreakAllPinLinks();
		const bool bOk = G->GetSchema()->TryCreateConnection(Out, In);
		if (!bOk) UE_LOG(LogLGAnimBP, Error, TEXT("could not link %s.%s -> %s.%s"), *Out->GetOwningNode()->GetName(), *Out->PinName.ToString(), *In->GetOwningNode()->GetName(), *In->PinName.ToString());
		return bOk;
	}

	template <typename T>
	T* Add(UEdGraph* G, int32 X, int32 Y, TFunctionRef<void(T*)> Setup)
	{
		FGraphNodeCreator<T> Creator(*G);
		T* N = Creator.CreateNode();
		N->NodePosX = X;
		N->NodePosY = Y;
		Setup(N);
		Creator.Finalize();
		return N;
	}

	void Dump(UAnimBlueprint* BP)
	{
		for (UEdGraph* G : BP->FunctionGraphs)
		{
			if (!G) continue;
			UE_LOG(LogLGAnimBP, Display, TEXT("%s graph %s: %d nodes"), *BP->GetName(), *G->GetName(), G->Nodes.Num());
			for (UEdGraphNode* N : G->Nodes)
			{
				FString Links;
				for (UEdGraphPin* P : N->Pins)
					for (UEdGraphPin* L : P->LinkedTo)
						if (P->Direction == EGPD_Input) Links += FString::Printf(TEXT(" [%s <- %s.%s]"), *P->PinName.ToString(), *L->GetOwningNode()->GetName(), *L->PinName.ToString());
				UE_LOG(LogLGAnimBP, Display, TEXT("  %s (%s)%s"), *N->GetName(), *N->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Links);
			}
		}
	}

	bool CompileAndSave(UAnimBlueprint* BP)
	{
		FCompilerResultsLog Results;
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::None, &Results);
		for (const TSharedRef<FTokenizedMessage>& M : Results.Messages)
			if (M->GetSeverity() <= EMessageSeverity::Warning) UE_LOG(LogLGAnimBP, Warning, TEXT("%s: %s"), *BP->GetName(), *M->ToText().ToString());
		if (BP->Status == BS_Error)
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("%s failed to compile"), *BP->GetName());
			return false;
		}
		UPackage* Package = BP->GetOutermost();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, BP, *File, Args);
		UE_LOG(LogLGAnimBP, Display, TEXT("%s compiled (status %d), saved %d"), *BP->GetName(), static_cast<int32>(BP->Status), bSaved);
		return bSaved;
	}

	bool BuildDriver()
	{
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, DriverMesh);
		if (!Mesh || !Mesh->GetSkeleton())
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("no %s: copy the Game Animation Sample content first"), DriverMesh);
			return false;
		}
		const FString Name = FPackageName::GetShortName(DriverPackage);
		UAnimBlueprint* BP = LoadObject<UAnimBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), DriverPackage, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!BP)
		{
			UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
			Factory->TargetSkeleton = Mesh->GetSkeleton();
			Factory->PreviewSkeletalMesh = Mesh;
			Factory->ParentClass = ULGDriverAnimInstance::StaticClass();
			Factory->BlueprintType = BPTYPE_Normal;
			UPackage* Package = CreatePackage(DriverPackage);
			Package->FullyLoad();
			BP = Cast<UAnimBlueprint>(Factory->FactoryCreateNew(UAnimBlueprint::StaticClass(), Package, FName(*Name), RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn));
		}
		UEdGraph* G = BP ? AnimGraphOf(BP) : nullptr;
		if (!G)
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("could not create %s"), DriverPackage);
			return false;
		}
		// rebuilt from scratch every run: everything but the output pose goes
		UAnimGraphNode_Root* Root = nullptr;
		for (int32 I = G->Nodes.Num() - 1; I >= 0; --I)
		{
			if (UAnimGraphNode_Root* R = Cast<UAnimGraphNode_Root>(G->Nodes[I])) Root = R;
			else G->RemoveNode(G->Nodes[I]);
		}
		if (!Root) return false;

		UAnimGraphNode_MotionMatching* MM = Add<UAnimGraphNode_MotionMatching>(G, -900, 0, [](UAnimGraphNode_MotionMatching* N)
		{
			SetNodeProp(N, TEXT("Database"), FallbackDb);
			SetNodeProp(N, TEXT("BlendTime"), TEXT("0.35"));
			SetNodeProp(N, TEXT("PlayRate"), TEXT("(Min=0.85,Max=1.4)"));
			N->UpdateFunction.SetSelfMember(FName(TEXT("UpdateMotionMatching")));
		});
		UAnimGraphNode_Slot* Slot = Add<UAnimGraphNode_Slot>(G, -600, 0, [](UAnimGraphNode_Slot* N) { N->Node.SlotName = FName(TEXT("DefaultSlot")); });
		UAnimGraphNode_PoseSearchHistoryCollector* History = Add<UAnimGraphNode_PoseSearchHistoryCollector>(G, -300, 0, [](UAnimGraphNode_PoseSearchHistoryCollector* N)
		{
			SetNodeProp(N, TEXT("bGenerateTrajectory"), TEXT("True"));
		});
		bool bOk = Link(G, Pin(MM, TEXT("Pose"), EGPD_Output), Pin(Slot, TEXT("Source"), EGPD_Input));
		bOk &= Link(G, Pin(Slot, TEXT("Pose"), EGPD_Output), Pin(History, TEXT("Source"), EGPD_Input));
		bOk &= Link(G, Pin(History, TEXT("Pose"), EGPD_Output), Pin(Root, TEXT("Result"), EGPD_Input));
		if (!bOk) return false;
		Dump(BP);
		return CompileAndSave(BP);
	}

	bool RewireBody(const TCHAR* Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		UAnimBlueprint* BP = LoadObject<UAnimBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *Name));
		UEdGraph* G = BP ? AnimGraphOf(BP) : nullptr;
		if (!G) return false;
		// the template's foot IK Control Rig at the end of the graph pins the feet to the ik_foot bones, which the
		// retargeter leaves at the reference pose (loop 45 bot: the body ran with its feet fixed): bypass it, the
		// native foot IK in ULGAnimInstance does that job
		UAnimGraphNode_Root* Root = nullptr;
		UAnimGraphNode_Base* Rig = nullptr;
		for (UEdGraphNode* N : G->Nodes)
		{
			if (UAnimGraphNode_Root* R = Cast<UAnimGraphNode_Root>(N)) Root = R;
			if (N->GetClass()->GetName() == TEXT("AnimGraphNode_ControlRig")) Rig = Cast<UAnimGraphNode_Base>(N);
		}
		bool bChanged = false;
		if (Root && Rig)
		{
			UEdGraphPin* RigIn = Pin(Rig, TEXT("Source"), EGPD_Input);
			UEdGraphPin* RootIn = Pin(Root, TEXT("Result"), EGPD_Input);
			if (RigIn && RootIn && RigIn->LinkedTo.Num() && RootIn->LinkedTo.Num() && RootIn->LinkedTo[0]->GetOwningNode() == Rig)
			{
				UEdGraphPin* Before = RigIn->LinkedTo[0];
				bChanged = Link(G, Before, RootIn);
				UE_LOG(LogLGAnimBP, Display, TEXT("%s: foot IK Control Rig bypassed (%d)"), *Name, bChanged);
			}
		}
		UAnimGraphNode_Slot* Slot = nullptr;
		for (UEdGraphNode* N : G->Nodes)
		{
			if (Cast<UAnimGraphNode_RetargetPoseFromMesh>(N))
			{
				UE_LOG(LogLGAnimBP, Display, TEXT("%s: already retargets from the driver"), *Name);
				return bChanged ? CompileAndSave(BP) : true;
			}
			if (UAnimGraphNode_Slot* S = Cast<UAnimGraphNode_Slot>(N))
				if (S->Node.SlotName == FName(TEXT("DefaultSlot"))) Slot = S;
		}
		UEdGraphPin* SlotIn = Slot ? Pin(Slot, TEXT("Source"), EGPD_Input) : nullptr;
		if (!SlotIn || SlotIn->LinkedTo.Num() == 0)
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("%s: no linked DefaultSlot in the anim graph"), *Name);
			Dump(BP);
			return false;
		}
		UEdGraphPin* Old = SlotIn->LinkedTo[0];
		const int32 X = Slot->NodePosX, Y = Slot->NodePosY;
		UAnimGraphNode_RetargetPoseFromMesh* Retarget = Add<UAnimGraphNode_RetargetPoseFromMesh>(G, X - 700, Y - 260, [](UAnimGraphNode_RetargetPoseFromMesh* N)
		{
			SetNodeProp(N, TEXT("RetargetFrom"), TEXT("ParentSkeletalMeshComponent"));
			SetNodeProp(N, TEXT("IKRetargeterAsset"), Retargeter);
		});
		UAnimGraphNode_BlendListByBool* Blend = Add<UAnimGraphNode_BlendListByBool>(G, X - 300, Y, [](UAnimGraphNode_BlendListByBool* N) {});
		SetNodeProp(Blend, TEXT("BlendTime"), TEXT("(0.2,0.2)"));
		UK2Node_VariableGet* Use = Add<UK2Node_VariableGet>(G, X - 650, Y + 200, [](UK2Node_VariableGet* N) { N->VariableReference.SetSelfMember(FName(TEXT("bUseDriver"))); });
		bool bOk = Link(G, Pin(Retarget, TEXT("Pose"), EGPD_Output), Pin(Blend, TEXT("BlendPose_0"), EGPD_Input));
		bOk &= Link(G, Old, Pin(Blend, TEXT("BlendPose_1"), EGPD_Input));
		bOk &= Link(G, Pin(Use, TEXT("bUseDriver"), EGPD_Output), Pin(Blend, TEXT("bActiveValue"), EGPD_Input));
		bOk &= Link(G, Pin(Blend, TEXT("Pose"), EGPD_Output), SlotIn);
		if (!bOk) return false;
		Dump(BP);
		return CompileAndSave(BP);
	}

	// a hero body (Scripts/build_v06.py heroes: a free Epic hero pack's mesh, renamed and re-materialed, with its
	// own skeleton): its AnimBP takes the hidden driver's motion-matched pose through the body's own retargeter, then
	// a DefaultSlot plays the body's own hand-keyed clips (attacks, hit reactions, deaths: Data/AnimMapV06.csv) over it
	bool BuildHero(const FString& Name)
	{
		const FString Dir = FString::Printf(TEXT("/Game/Characters/V06/%s"), *Name);
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s/SKM_%s.SKM_%s"), *Dir, *Name, *Name));
		const FString RTG = FString::Printf(TEXT("%s/RTG_V06_%s.RTG_V06_%s"), *Dir, *Name, *Name);
		if (!Mesh || !Mesh->GetSkeleton() || !LoadObject<UIKRetargeter>(nullptr, *RTG))
		{
			UE_LOG(LogLGAnimBP, Error, TEXT("hero %s: no mesh/skeleton or no %s (run build_v06 heroes first)"), *Name, *RTG);
			return false;
		}
		const FString Package = FString::Printf(TEXT("%s/ABP_%s"), *Dir, *Name);
		const FString Short = FPackageName::GetShortName(Package);
		UAnimBlueprint* BP = LoadObject<UAnimBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, *Short), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (BP && BP->TargetSkeleton != Mesh->GetSkeleton()) BP = nullptr;
		if (!BP)
		{
			UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
			Factory->TargetSkeleton = Mesh->GetSkeleton();
			Factory->PreviewSkeletalMesh = Mesh;
			Factory->ParentClass = UAnimInstance::StaticClass();
			Factory->BlueprintType = BPTYPE_Normal;
			UPackage* Pkg = CreatePackage(*Package);
			Pkg->FullyLoad();
			BP = Cast<UAnimBlueprint>(Factory->FactoryCreateNew(UAnimBlueprint::StaticClass(), Pkg, FName(*Short), RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn));
		}
		UEdGraph* G = BP ? AnimGraphOf(BP) : nullptr;
		if (!G) return false;
		UAnimGraphNode_Root* Root = nullptr;
		for (int32 I = G->Nodes.Num() - 1; I >= 0; --I)
		{
			if (UAnimGraphNode_Root* R = Cast<UAnimGraphNode_Root>(G->Nodes[I])) Root = R;
			else G->RemoveNode(G->Nodes[I]);
		}
		if (!Root) return false;
		UAnimGraphNode_RetargetPoseFromMesh* Retarget = Add<UAnimGraphNode_RetargetPoseFromMesh>(G, -700, 0, [&RTG](UAnimGraphNode_RetargetPoseFromMesh* N)
		{
			SetNodeProp(N, TEXT("RetargetFrom"), TEXT("ParentSkeletalMeshComponent"));
			SetNodeProp(N, TEXT("IKRetargeterAsset"), *RTG);
		});
		UAnimGraphNode_Slot* Slot = Add<UAnimGraphNode_Slot>(G, -350, 0, [](UAnimGraphNode_Slot* N) { N->Node.SlotName = FName(TEXT("DefaultSlot")); });
		bool bOk = Link(G, Pin(Retarget, TEXT("Pose"), EGPD_Output), Pin(Slot, TEXT("Source"), EGPD_Input));
		bOk &= Link(G, Pin(Slot, TEXT("Pose"), EGPD_Output), Pin(Root, TEXT("Result"), EGPD_Input));
		if (!bOk) return false;
		Dump(BP);
		return CompileAndSave(BP);
	}
}

ULGBuildAnimBPCommandlet::ULGBuildAnimBPCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 ULGBuildAnimBPCommandlet::Main(const FString& Params)
{
	if (Params.Contains(TEXT("-bones")))
	{
		// the retargeter's chains and goals against the bodies' bones (a chain whose bones a body lacks stays at its
		// reference pose under Retarget Pose From Mesh)
		const UIKRetargeter* RTG = LoadObject<UIKRetargeter>(nullptr, Retargeter);
		const UIKRigDefinition* Rigs[2] = { RTG ? RTG->GetIKRig(ERetargetSourceOrTarget::Source) : nullptr, RTG ? RTG->GetIKRig(ERetargetSourceOrTarget::Target) : nullptr };
		for (int32 R = 0; R < 2; ++R)
		{
			if (!Rigs[R]) { UE_LOG(LogLGAnimBP, Error, TEXT("retargeter %s rig missing"), R ? TEXT("target") : TEXT("source")); continue; }
			FString Chains;
			for (const FBoneChain& C : Rigs[R]->GetRetargetChains()) Chains += FString::Printf(TEXT(" %s[%s..%s goal %s]"), *C.ChainName.ToString(), *C.StartBone.BoneName.ToString(), *C.EndBone.BoneName.ToString(), *C.IKGoalName.ToString());
			FString Goals;
			for (const UIKRigEffectorGoal* G : Rigs[R]->GetGoalArray()) if (G) Goals += FString::Printf(TEXT(" %s@%s"), *G->GoalName.ToString(), *G->BoneName.ToString());
			UE_LOG(LogLGAnimBP, Display, TEXT("%s rig %s: chains%s | goals%s"), R ? TEXT("target") : TEXT("source"), *Rigs[R]->GetName(), *Chains, *Goals);
		}
		for (const TCHAR* Path : { TEXT("/Game/Characters/V02/Arin/SKM_Arin.SKM_Arin"), TEXT("/Game/Characters/V02/RaiderA/SKM_RaiderA.SKM_RaiderA"), DriverMesh })
			if (const USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, Path))
			{
				const FReferenceSkeleton& Ref = M->GetRefSkeleton();
				FString Names;
				for (int32 B = 0; B < Ref.GetNum(); ++B) Names += TEXT(" ") + Ref.GetBoneName(B).ToString();
				UE_LOG(LogLGAnimBP, Display, TEXT("%s: %d bones:%s"), *M->GetName(), Ref.GetNum(), *Names);
			}
		return 0;
	}
	if (Params.Contains(TEXT("-dump")))
	{
		for (const TCHAR* Path : Bodies)
			if (UAnimBlueprint* BP = LoadObject<UAnimBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPackageName::GetShortName(Path))))
				Dump(BP);
		return 0;
	}
	if (FString Heroes; FParse::Value(*Params, TEXT("hero="), Heroes, false))
	{
		TArray<FString> Names;
		Heroes.ParseIntoArray(Names, TEXT(","));
		int32 Bad = 0;
		for (const FString& N : Names) Bad += BuildHero(N) ? 0 : 1;
		UE_LOG(LogLGAnimBP, Display, TEXT("LGBuildAnimBP heroes done, %d failed"), Bad);
		return Bad;
	}
	int32 Failed = BuildDriver() ? 0 : 1;
	for (const TCHAR* Path : Bodies) Failed += RewireBody(Path) ? 0 : 1;
	UE_LOG(LogLGAnimBP, Display, TEXT("LGBuildAnimBP done, %d failed"), Failed);
	return Failed;
}
