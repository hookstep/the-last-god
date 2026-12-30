// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGBuildVFXCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLGVFX, Log, All);

namespace
{
	const TCHAR* Templates[] = { TEXT("DirectionalBurst"), TEXT("OmnidirectionalBurst"), TEXT("Fountain"), TEXT("HangingParticulates"),
		TEXT("BlowingParticles"), TEXT("SingleLoopingParticle"), TEXT("SimpleSpriteBurst"), TEXT("UpwardMeshBurst"), TEXT("LocationBasedRibbon"), TEXT("Minimal") };

	UNiagaraEmitter* LoadTemplate(const FString& Name)
	{
		const FString Path = Name.StartsWith(TEXT("/")) ? Name : FString::Printf(TEXT("/Niagara/DefaultAssets/Templates/Emitters/%s.%s"), *Name, *Name);
		return LoadObject<UNiagaraEmitter>(nullptr, *Path);
	}

	FString ValueString(const FNiagaraParameterStore& Store, const FNiagaraVariable& V)
	{
		const FNiagaraTypeDefinition& T = V.GetType();
		if (T == FNiagaraTypeDefinition::GetFloatDef()) return FString::SanitizeFloat(Store.GetParameterValue<float>(V));
		if (T == FNiagaraTypeDefinition::GetIntDef() || T.IsEnum()) return FString::FromInt(Store.GetParameterValue<int32>(V));
		if (T == FNiagaraTypeDefinition::GetBoolDef()) return Store.GetParameterValue<FNiagaraBool>(V).GetValue() ? TEXT("true") : TEXT("false");
		if (T == FNiagaraTypeDefinition::GetVec2Def()) { const FVector2f X = Store.GetParameterValue<FVector2f>(V); return FString::Printf(TEXT("[%g, %g]"), X.X, X.Y); }
		if (T == FNiagaraTypeDefinition::GetVec3Def() || T == FNiagaraTypeDefinition::GetPositionDef()) { const FVector3f X = Store.GetParameterValue<FVector3f>(V); return FString::Printf(TEXT("[%g, %g, %g]"), X.X, X.Y, X.Z); }
		if (T == FNiagaraTypeDefinition::GetVec4Def()) { const FVector4f X = Store.GetParameterValue<FVector4f>(V); return FString::Printf(TEXT("[%g, %g, %g, %g]"), X.X, X.Y, X.Z, X.W); }
		if (T == FNiagaraTypeDefinition::GetColorDef()) { const FLinearColor X = Store.GetParameterValue<FLinearColor>(V); return FString::Printf(TEXT("[%g, %g, %g, %g]"), X.R, X.G, X.B, X.A); }
		return FString::Printf(TEXT("<%s>"), *T.GetName());
	}

	bool SetValue(FNiagaraParameterStore& Store, const FNiagaraVariable& V, const TSharedPtr<FJsonValue>& J)
	{
		const FNiagaraTypeDefinition& T = V.GetType();
		TArray<double> A;
		if (J->Type == EJson::Array) for (const TSharedPtr<FJsonValue>& X : J->AsArray()) A.Add(X->AsNumber());
		auto N = [&A](int32 I, double D = 0.0) { return static_cast<float>(A.IsValidIndex(I) ? A[I] : D); };
		if (T == FNiagaraTypeDefinition::GetFloatDef()) return Store.SetParameterValue<float>(static_cast<float>(J->AsNumber()), V);
		if (T == FNiagaraTypeDefinition::GetIntDef() || T.IsEnum()) return Store.SetParameterValue<int32>(static_cast<int32>(J->AsNumber()), V);
		if (T == FNiagaraTypeDefinition::GetBoolDef()) return Store.SetParameterValue<FNiagaraBool>(FNiagaraBool(J->AsBool()), V);
		if (T == FNiagaraTypeDefinition::GetVec2Def()) return Store.SetParameterValue<FVector2f>(FVector2f(N(0), N(1)), V);
		if (T == FNiagaraTypeDefinition::GetVec3Def() || T == FNiagaraTypeDefinition::GetPositionDef()) return Store.SetParameterValue<FVector3f>(FVector3f(N(0), N(1), N(2)), V);
		if (T == FNiagaraTypeDefinition::GetVec4Def()) return Store.SetParameterValue<FVector4f>(FVector4f(N(0), N(1), N(2), N(3, 1.0)), V);
		if (T == FNiagaraTypeDefinition::GetColorDef()) return Store.SetParameterValue<FLinearColor>(FLinearColor(N(0), N(1), N(2), N(3, 1.0)), V);
		return false;
	}

	// a JSON value as ImportText reads it (numbers, booleans, enum names / object paths as strings, arrays as structs)
	FString ImportTextOf(const FProperty* P, const TSharedPtr<FJsonValue>& V)
	{
		if (V->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			auto N = [&A](int32 I, double D = 0.0) { return A.IsValidIndex(I) ? A[I]->AsNumber() : D; };
			if (const FStructProperty* S = CastField<FStructProperty>(P))
			{
				const FName T = S->Struct->GetFName();
				if (T == NAME_LinearColor) return FString::Printf(TEXT("(R=%f,G=%f,B=%f,A=%f)"), N(0), N(1), N(2), N(3, 1.0));
				if (T == NAME_Vector2D || T == TEXT("Vector2f")) return FString::Printf(TEXT("(X=%f,Y=%f)"), N(0), N(1));
				if (T == TEXT("Box")) return FString::Printf(TEXT("(Min=(X=%f,Y=%f,Z=%f),Max=(X=%f,Y=%f,Z=%f),IsValid=True)"), N(0), N(1), N(2), N(3), N(4), N(5));
				return FString::Printf(TEXT("(X=%f,Y=%f,Z=%f)"), N(0), N(1), N(2));
			}
		}
		if (V->Type == EJson::Boolean) return V->AsBool() ? TEXT("True") : TEXT("False");
		if (V->Type == EJson::Number) return FString::SanitizeFloat(V->AsNumber());
		return V->AsString();
	}

	int32 SetProps(UStruct* Type, void* Container, const TSharedPtr<FJsonObject>& Values, const FString& What)
	{
		int32 Set = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& It : Values->Values)
		{
			FProperty* P = FindFProperty<FProperty>(Type, *It.Key);
			if (!P) { UE_LOG(LogLGVFX, Warning, TEXT("%s.%s: no such property"), *What, *It.Key); continue; }
			const FString Text = ImportTextOf(P, It.Value);
			if (!P->ImportText_Direct(*Text, P->ContainerPtrToValuePtr<void>(Container), nullptr, PPF_None)) { UE_LOG(LogLGVFX, Warning, TEXT("%s.%s: cannot read '%s'"), *What, *It.Key, *Text); }
			else ++Set;
		}
		return Set;
	}

	// every script that can hold this emitter's rapid-iteration parameters (its own, and the system's, which carry
	// the emitter spawn / update modules after a compile)
	TArray<UNiagaraScript*> ScriptsOf(UNiagaraSystem* System, FVersionedNiagaraEmitterData* Data)
	{
		TArray<UNiagaraScript*> Scripts;
		if (Data) Data->GetScripts(Scripts, false);
		Scripts.Add(System->GetSystemSpawnScript());
		Scripts.Add(System->GetSystemUpdateScript());
		Scripts.RemoveAll([](const UNiagaraScript* S) { return S == nullptr; });
		return Scripts;
	}

	void Dump(UNiagaraSystem* System)
	{
		for (const FNiagaraEmitterHandle& H : System->GetEmitterHandles())
		{
			FVersionedNiagaraEmitterData* Data = H.GetEmitterData();
			UE_LOG(LogLGVFX, Display, TEXT("== emitter %s (sim %d)"), *H.GetUniqueInstanceName(), Data ? static_cast<int32>(Data->SimTarget) : -1);
			TSet<FString> Seen;
			for (UNiagaraScript* S : ScriptsOf(System, Data))
			{
				TArray<FNiagaraVariable> Vars;
				S->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					const FString Name = V.GetName().ToString();
					if (Seen.Contains(Name)) continue;
					Seen.Add(Name);
					UE_LOG(LogLGVFX, Display, TEXT("   %-80s %-14s = %s"), *Name, *V.GetType().GetName(), *ValueString(S->RapidIterationParameters, V));
				}
			}
			if (Data)
				for (const UNiagaraRendererProperties* R : Data->GetRenderers())
					UE_LOG(LogLGVFX, Display, TEXT("   renderer %s"), *R->GetClass()->GetName());
		}
	}

	UNiagaraSystem* NewSystem(UObject* Outer, const FString& Name)
	{
		if (UNiagaraSystem* Old = FindObject<UNiagaraSystem>(Outer, *Name)) Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		UNiagaraSystem* System = NewObject<UNiagaraSystem>(Outer, *Name, RF_Public | RF_Standalone | RF_Transactional);
		UNiagaraSystemFactoryNew::InitializeSystem(System, true);
		return System;
	}

	bool Compile(UNiagaraSystem* System)
	{
		System->RequestCompile(true);
		System->WaitForCompilationComplete(true, false);
		return true;
	}
}

ULGBuildVFXCommandlet::ULGBuildVFXCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 ULGBuildVFXCommandlet::Main(const FString& Params)
{
	if (Params.Contains(TEXT("-dump")))
	{
		for (const TCHAR* T : Templates)
		{
			UNiagaraEmitter* E = LoadTemplate(T);
			if (!E) { UE_LOG(LogLGVFX, Warning, TEXT("no template %s"), T); continue; }
			UNiagaraSystem* System = NewSystem(GetTransientPackage(), FString(TEXT("Dump_")) + T);
			FNiagaraEditorUtilities::AddEmitterToSystem(*System, *E, E->GetExposedVersion().VersionGuid, true);
			Compile(System);
			UE_LOG(LogLGVFX, Display, TEXT("######## template %s"), T);
			Dump(System);
		}
		return 0;
	}

	FString SpecFile;
	FParse::Value(*Params, TEXT("spec="), SpecFile);
	FString Text;
	TSharedPtr<FJsonObject> Spec;
	if (SpecFile.IsEmpty() || !FFileHelper::LoadFileToString(Text, *SpecFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Spec) || !Spec.IsValid())
	{
		UE_LOG(LogLGVFX, Error, TEXT("LGBuildVFX: -spec=<json> missing or invalid (%s)"), *SpecFile);
		return 1;
	}
	FString Only;
	FParse::Value(*Params, TEXT("only="), Only);
	int32 Built = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& SysIt : Spec->GetObjectField(TEXT("systems"))->Values)
	{
		if (!Only.IsEmpty() && !Only.Contains(SysIt.Key)) continue;
		const TSharedPtr<FJsonObject> SysSpec = SysIt.Value->AsObject();
		const FString PackageName = FString::Printf(TEXT("/Game/VFX/%s"), *SysIt.Key);
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UNiagaraSystem* System = NewSystem(Package, SysIt.Key);
		int32 Values = 0;
		for (const TSharedPtr<FJsonValue>& EmV : SysSpec->GetArrayField(TEXT("emitters")))
		{
			const TSharedPtr<FJsonObject> Em = EmV->AsObject();
			UNiagaraEmitter* Template = LoadTemplate(Em->GetStringField(TEXT("template")));
			if (!Template) { UE_LOG(LogLGVFX, Error, TEXT("%s: no template %s"), *SysIt.Key, *Em->GetStringField(TEXT("template"))); continue; }
			const FGuid Id = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template, Template->GetExposedVersion().VersionGuid, true);
			FNiagaraEmitterHandle* Handle = System->GetEmitterHandles().FindByPredicate([&Id](const FNiagaraEmitterHandle& H) { return H.GetId() == Id; });
			if (!Handle) continue;
			FVersionedNiagaraEmitterData* Data = Handle->GetEmitterData();
			if (const TSharedPtr<FJsonObject>* EmProps; Em->TryGetObjectField(TEXT("emitter"), EmProps) && Data)
				Values += SetProps(FVersionedNiagaraEmitterData::StaticStruct(), Data, *EmProps, SysIt.Key + TEXT(".emitter"));
			// compile once so the system scripts carry this emitter's spawn/update parameters, then set the inputs
			Compile(System);
			const FString Emitter = Handle->GetUniqueInstanceName();
			if (const TSharedPtr<FJsonObject>* Inputs; Em->TryGetObjectField(TEXT("inputs"), Inputs))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& In : (*Inputs)->Values)
				{
					int32 Hits = 0;
					for (UNiagaraScript* S : ScriptsOf(System, Data))
					{
						TArray<FNiagaraVariable> Vars;
						S->RapidIterationParameters.GetParameters(Vars);
						for (const FNiagaraVariable& V : Vars)
						{
							const FString Name = V.GetName().ToString();
							if (Name.Contains(TEXT(".") + Emitter + TEXT(".")) && Name.EndsWith(TEXT(".") + In.Key) && SetValue(S->RapidIterationParameters, V, In.Value)) ++Hits;
						}
					}
					if (Hits == 0) { UE_LOG(LogLGVFX, Warning, TEXT("%s/%s: no input %s"), *SysIt.Key, *Emitter, *In.Key); }
					else ++Values;
				}
			}
			if (const TSharedPtr<FJsonObject>* Rends; Em->TryGetObjectField(TEXT("renderers"), Rends) && Data)
				for (UNiagaraRendererProperties* R : Data->GetRenderers())
				{
					FString Key = R->GetClass()->GetName();
					Key.RemoveFromStart(TEXT("Niagara"));
					Key.RemoveFromEnd(TEXT("Properties"));
					if (const TSharedPtr<FJsonObject>* RP; (*Rends)->TryGetObjectField(Key, RP)) Values += SetProps(R->GetClass(), R, *RP, SysIt.Key + TEXT(".") + Key);
				}
		}
		if (const TSharedPtr<FJsonObject>* SysProps; SysSpec->TryGetObjectField(TEXT("system"), SysProps)) Values += SetProps(UNiagaraSystem::StaticClass(), System, *SysProps, SysIt.Key + TEXT(".system"));
		Compile(System);
		System->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(System);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, System, *File, Args);
		UE_LOG(LogLGVFX, Display, TEXT("LGBuildVFX %s: %d emitters, %d values, saved %d"), *SysIt.Key, System->GetEmitterHandles().Num(), Values, bSaved);
		if (Params.Contains(TEXT("-verbose"))) Dump(System);
		Built += bSaved ? 1 : 0;
	}
	UE_LOG(LogLGVFX, Display, TEXT("LGBuildVFX done: %d systems"), Built);
	return 0;
}
