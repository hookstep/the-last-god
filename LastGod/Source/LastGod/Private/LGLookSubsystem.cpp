// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGLookSubsystem.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGRules.h"
#include "LastGod.h"
#include "LGCameraRig.h"
#include "LGCharacter.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/LightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "LGCameraGuard.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs LookCommand(TEXT("lg.Look"), TEXT("Re-apply Content/Data/Look.json (or the file given)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULGLookSubsystem* Look = World ? World->GetSubsystem<ULGLookSubsystem>() : nullptr) Look->Apply(Args.Num() ? Args[0] : FString());
		}));

	// a JSON value as the text FProperty::ImportText reads
	FString ToImportText(const FProperty* P, const TSharedPtr<FJsonValue>& V)
	{
		if (V->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			auto N = [&A](int32 I, double Default = 0.0) { return A.IsValidIndex(I) ? A[I]->AsNumber() : Default; };
			if (const FStructProperty* S = CastField<FStructProperty>(P))
			{
				const FName T = S->Struct->GetFName();
				if (T == NAME_LinearColor) return FString::Printf(TEXT("(R=%f,G=%f,B=%f,A=%f)"), N(0), N(1), N(2), N(3, 1.0));
				if (T == NAME_Color) return FString::Printf(TEXT("(R=%d,G=%d,B=%d,A=%d)"), FMath::RoundToInt(N(0)), FMath::RoundToInt(N(1)), FMath::RoundToInt(N(2)), FMath::RoundToInt(N(3, 255.0)));
				if (T == NAME_Vector4) return FString::Printf(TEXT("(X=%f,Y=%f,Z=%f,W=%f)"), N(0), N(1), N(2), N(3, 1.0));
				if (T == NAME_Rotator) return FString::Printf(TEXT("(Pitch=%f,Yaw=%f,Roll=%f)"), N(0), N(1), N(2));
				if (T == NAME_Vector2D) return FString::Printf(TEXT("(X=%f,Y=%f)"), N(0), N(1));
				return FString::Printf(TEXT("(X=%f,Y=%f,Z=%f)"), N(0), N(1), N(2));
			}
		}
		if (V->Type == EJson::Boolean) return V->AsBool() ? TEXT("True") : TEXT("False");
		if (V->Type == EJson::Number) return FString::SanitizeFloat(V->AsNumber());
		return V->AsString();
	}

	// Set every key of Values on the struct/object at Container (Type), turning on bOverride_<Key> where one exists.
	int32 SetAll(UStruct* Type, void* Container, const TSharedPtr<FJsonObject>& Values, const TCHAR* What, TArray<FString>& Errors)
	{
		int32 Set = 0;
		for (const TPair<FString, TSharedPtr<FJsonValue>> It : Values->Values)
		{
			if (It.Key == TEXT("Rotation") || It.Key.StartsWith(TEXT("_"))) continue;
			FProperty* P = FindFProperty<FProperty>(Type, *It.Key);
			if (!P) { Errors.Add(FString::Printf(TEXT("%s.%s: no such property"), What, *It.Key)); continue; }
			const FString Text = ToImportText(P, It.Value);
			if (!P->ImportText_Direct(*Text, P->ContainerPtrToValuePtr<void>(Container), nullptr, PPF_None))
			{
				Errors.Add(FString::Printf(TEXT("%s.%s: cannot read '%s'"), What, *It.Key, *Text));
				continue;
			}
			if (FBoolProperty* Override = FindFProperty<FBoolProperty>(Type, *(TEXT("bOverride_") + It.Key))) Override->SetPropertyValue_InContainer(Container, true);
			++Set;
		}
		return Set;
	}

	template <typename TComp>
	TComp* FirstComponent(UWorld* World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
			if (TComp* C = It->FindComponentByClass<TComp>()) return C;
		return nullptr;
	}
}

// (the weakest phones: r.SkyLight.RealTimeReflectionCapture 0). Every other phone captures all the time and comes in none
// of what this gates
static bool SkyOnce()
{
	static const IConsoleVariable* AllTheTime = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SkyLight.RealTimeReflectionCapture"));
	return AllTheTime && AllTheTime->GetInt() == 0;
}

uint32 ULGLookSubsystem::LookAtDomes(const USkyLightComponent* Sky, bool& bAllDrawn, float& Near) const
{
	uint32 Drawn = 0;
	bAllDrawn = true;
	Near = 0.f;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || C->Bounds.SphereRadius <= 20000.f || It->IsHidden() || !C->IsVisible()) continue;
		const UMaterialInterface* M = C->GetMaterial(0);
		if (!M || !M->GetMaterial() || !M->GetMaterial()->bIsSky) continue;
		if (!C->GetSceneProxy()) { bAllDrawn = false; continue; }
		Drawn = FMath::Max<uint32>(1, HashCombineFast(Drawn, C->GetUniqueID()));
		// (it stands nearer than the engine looks, 1,500 m: LGCore::Graphics::SkyCaptureNear)
		const float This = LGCore::Graphics::SkyCaptureNear(static_cast<float>(C->Bounds.BoxExtent.GetMin()), static_cast<float>(FVector::Dist(C->Bounds.Origin, Sky->GetComponentLocation())));
		if (This > 0.f) Near = Near > 0.f ? FMath::Min(Near, This) : This;
	}
	return Drawn;
}

void ULGLookSubsystem::CaptureSkyOnce(USkyLightComponent* Sky, bool bEvenWithout)
{
	bool bAllDrawn = true;
	float Near = 0.f;
	const uint32 Drawn = LookAtDomes(Sky, bAllDrawn, Near);
	bSkyOwed = !bAllDrawn;
	SkyLooks = 3;
	// (a dome still to come: the light stays as it was until TickSkyOnce sees it, no dark second in between)
	if (!bAllDrawn && !bEvenWithout) return;
	if (Near > 0.f) Sky->SkyDistanceThreshold = Near;
	Sky->RecaptureSky();
	SkyDrawn = Drawn;
	UE_LOG(LogLastGod, Log, TEXT("Look: the sky light captured once, from %.0f m on%s%s"), Sky->SkyDistanceThreshold / 100.f, Near > 0.f ? TEXT("") : TEXT(" (no dome of sky drawn)"), bSkyOwed ? TEXT(", again once every dome is in") : TEXT(""));
}

void ULGLookSubsystem::TickSkyOnce(bool bNow)
{
	if (!SkyOnce()) return;
	const double Now = FPlatformTime::Seconds();
	if (SkyLooks > 0) --SkyLooks;
	else if (!bNow && Now < SkyLookAt) return;
	SkyLookAt = Now + 1.0;
	if (!SkyOf.IsValid()) SkyOf = FirstComponent<USkyLightComponent>(GetWorld());
	USkyLightComponent* Sky = SkyOf.Get();
	if (!Sky) return;
	if (bNow) { CaptureSkyOnce(Sky, true); return; }
	bool bAllDrawn = true;
	float Near = 0.f;
	const uint32 Drawn = LookAtDomes(Sky, bAllDrawn, Near);
	if (!bAllDrawn) bSkyOwed = true;
	else if (LGCore::Graphics::SkyOnceAgain(bAllDrawn, Drawn, SkyDrawn, bSkyOwed)) CaptureSkyOnce(Sky, false);
}

int32 ULGLookSubsystem::Apply(const FString& Path)
{
	UWorld* World = GetWorld();
	const FString File = Path.IsEmpty() ? FPaths::ProjectContentDir() / TEXT("Data/Look.json") : Path;
	FString Text;
	if (!World || !FFileHelper::LoadFileToString(Text, *File)) return 0;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogLastGod, Error, TEXT("Look: %s is not valid JSON"), *File);
		return 0;
	}
	// "Mobile" holds the same sections for the phone's renderer (no Lumen: the desktop look's shadows went
	// black and its grade muddy there); its fields go over the look's own, section by section, on a mobile feature level
	if (const TSharedPtr<FJsonObject>* Mobile; World->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1 && Root->TryGetObjectField(TEXT("Mobile"), Mobile))
		for (const auto& Sec : (*Mobile)->Values)
		{
			const TSharedPtr<FJsonObject>* Own;
			if (Sec.Value->Type == EJson::Object && Root->TryGetObjectField(Sec.Key, Own))
				for (const auto& F : Sec.Value->AsObject()->Values) (*Own)->SetField(F.Key, F.Value);
			else Root->SetField(Sec.Key, Sec.Value);
		}
	int32 Set = 0;
	TArray<FString> Errors;

	if (const TSharedPtr<FJsonObject>* CVars; Root->TryGetObjectField(TEXT("CVars"), CVars))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*CVars)->Values)
		{
			// on a phone the screen percentage belongs to ULGPerfSubsystem (the governor's step and the player's
			// preset); the look's "Mobile" 100 % set it back to full on every map, so neither ever took effect in play
			if (World->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1 && It.Key.Equals(TEXT("r.ScreenPercentage"), ESearchCase::IgnoreCase)) continue;
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*It.Key))
			{
				V->Set(*ToImportText(nullptr, It.Value), ECVF_SetByCode);
				++Set;
			}
			else Errors.Add(FString::Printf(TEXT("CVars.%s: unknown"), *It.Key));
		}
	}

	if (const TSharedPtr<FJsonObject>* PP; Root->TryGetObjectField(TEXT("PostProcess"), PP))
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
			if (It->bUnbound)
			{
				Set += SetAll(FPostProcessSettings::StaticStruct(), &It->Settings, *PP, TEXT("PostProcess"), Errors);
				break;
			}

	// components of the lighting actors; a "Rotation" turns the owning actor
	const auto ApplyComponent = [&](const TCHAR* Key, USceneComponent* C)
	{
		const TSharedPtr<FJsonObject>* Obj;
		if (!C || !Root->TryGetObjectField(Key, Obj)) return;
		C->SetMobility(EComponentMobility::Movable);
		Set += SetAll(C->GetClass(), C, *Obj, Key, Errors);
		const TArray<TSharedPtr<FJsonValue>>* Rot;
		if ((*Obj)->TryGetArrayField(TEXT("Rotation"), Rot) && Rot->Num() >= 2)
		{
			C->GetOwner()->SetActorRotation(FRotator((*Rot)[0]->AsNumber(), (*Rot)[1]->AsNumber(), Rot->Num() > 2 ? (*Rot)[2]->AsNumber() : 0.0));
			++Set;
		}
		C->MarkRenderStateDirty();
	};
	// (what the sun's shadow reach was before this look, so a look that sets it back can be held to the map's own)
	if (const UDirectionalLightComponent* Was = FirstComponent<UDirectionalLightComponent>(World))
		UE_LOG(LogLastGod, Log, TEXT("Look: the sun's shadow reach before %s: %.0f cm in %d cascades (exponent %.1f)"), *FPaths::GetCleanFilename(File), Was->DynamicShadowDistanceMovableLight, Was->DynamicShadowCascades, Was->CascadeDistributionExponent);
	UDirectionalLightComponent* const Sunlight = FirstComponent<UDirectionalLightComponent>(World);
	ApplyComponent(TEXT("Sun"), Sunlight);
	// (the engine's profile for iPhone and iPad multiplies the share over which the shade's end fades by 2.5: LGCore/LGRules.h ShadeSoftEnd.
	// Only what a look states itself; the engine's own 0.1 stays as it is there)
	if (const TSharedPtr<FJsonObject>* SunJ = nullptr; Sunlight && Root->TryGetObjectField(TEXT("Sun"), SunJ) && SunJ && (*SunJ)->HasField(TEXT("ShadowDistanceFadeoutFraction")))
	{
		const IConsoleVariable* Times = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.CSMShadowDistanceFadeoutMultiplier"));
		Sunlight->ShadowDistanceFadeoutFraction = LGCore::ShadeSoftEnd(Sunlight->ShadowDistanceFadeoutFraction, Times ? Times->GetFloat() : 1.f);
	}
	ApplyComponent(TEXT("Fog"), FirstComponent<UExponentialHeightFogComponent>(World));
	ApplyComponent(TEXT("Atmosphere"), FirstComponent<USkyAtmosphereComponent>(World));
	ApplyComponent(TEXT("Clouds"), FirstComponent<UVolumetricCloudComponent>(World));
	// (the drake yard's storm): "SkyDome" sets the HDRI dome's own parameters (M_SkyHDRI: Intensity, the HDRI's
	// share; Horizon and HorizonIntensity, the band it fades to at the skyline) on every sky dome in the world (an IsSky
	// material on a mesh over 200 m across) through the dome's dynamic instance, before the sky light captures it again. A
	// look without it leaves the dome as the last look set it: a look that changes it is followed by one that sets it back
	if (const TSharedPtr<FJsonObject>* Dome; Root->TryGetObjectField(TEXT("SkyDome"), Dome))
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			UStaticMeshComponent* C = It->GetStaticMeshComponent();
			const UMaterialInterface* M = C ? C->GetMaterial(0) : nullptr;
			if (!C || C->Bounds.SphereRadius <= 20000.f || !M || !M->GetMaterial() || !M->GetMaterial()->bIsSky) continue;
			UMaterialInstanceDynamic* Mid = C->CreateDynamicMaterialInstance(0);
			if (!Mid) continue;
			for (const auto& F : (*Dome)->Values)   // (the key is a FString on the Mac and a shared one on Android)
			{
				if (FString(*F.Key).StartsWith(TEXT("_"))) continue;
				const TArray<TSharedPtr<FJsonValue>>* Rgb = nullptr;
				double V = 0.0;
				if (F.Value->TryGetArray(Rgb) && Rgb->Num() >= 3)
					Mid->SetVectorParameterValue(*F.Key, FLinearColor(static_cast<float>((*Rgb)[0]->AsNumber()), static_cast<float>((*Rgb)[1]->AsNumber()), static_cast<float>((*Rgb)[2]->AsNumber()), Rgb->Num() > 3 ? static_cast<float>((*Rgb)[3]->AsNumber()) : 1.f));
				else if (F.Value->TryGetNumber(V)) Mid->SetScalarParameterValue(*F.Key, static_cast<float>(V));
				else { Errors.Add(FString::Printf(TEXT("SkyDome.%s: a number or a colour"), *F.Key)); continue; }
				++Set;
			}
		}
	USkyLightComponent* Sky = FirstComponent<USkyLightComponent>(World);
	ApplyComponent(TEXT("SkyLight"), Sky);
	// (on the weakest phones the light is captured once, and that capture must see our dome of sky)
	if (Sky && SkyOnce()) CaptureSkyOnce(Sky, false);
	else if (Sky) Sky->RecaptureSky();

	// the level's light as one number for Arin's self-lit skin (the painted v7 head: LGCharacter.h), 1 = the
	// Village's day. A look can state it ("ArinLevelLight"); without that it is worked out from this look's sun and sky
	// light against the Village's own look file (sun 13 at 236, 242, 255; sky light 1.5), half each, so a dim chapter dims
	// him. (On the phone renderer the Village's sky light is applied at 1.8 and the Village itself comes out at 1.10; the
	// head's self-lit gain was set with that in.)
	{
		const auto Lum = [](const FColor& C) { return (0.3f * C.R + 0.59f * C.G + 0.11f * C.B) / 255.f; };
		const UDirectionalLightComponent* Sun = FirstComponent<UDirectionalLightComponent>(World);
		double Level = 0.5 * (Sun ? Sun->Intensity * Lum(Sun->LightColor) / (13.f * 0.947f) : 0.f) + 0.5 * (Sky ? Sky->Intensity / 1.5f : 0.f);
		const bool bStated = Root->TryGetNumberField(TEXT("ArinLevelLight"), Level);
		ArinLevelLight = static_cast<float>(Level);
		UE_LOG(LogLastGod, Log, TEXT("Look: level light %.2f for Arin's skin (%s; sun %.2f at %.3f, sky light %.2f)"), ArinLevelLight, bStated ? TEXT("stated by the look") : TEXT("from its sun and sky light"),
			Sun ? Sun->Intensity : 0.f, Sun ? Lum(Sun->LightColor) : 0.f, Sky ? Sky->Intensity : 0.f);
		if (ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			Arin->SetSkinLevelLight(static_cast<float>(Level));
			UE_LOG(LogLastGod, Log, TEXT("Look: Arin's level light %.2f (%s; sun %.2f at %.3f, sky light %.2f)"), Arin->GetSkinLevelLight(), bStated ? TEXT("stated by the look") : TEXT("from its sun and sky light"),
				Sun ? Sun->Intensity : 0.f, Sun ? Lum(Sun->LightColor) : 0.f, Sky ? Sky->Intensity : 0.f);
		}
	}

	// every point / spot light placed in the level (the fires, chimney glows, seal and shrine), e.g. their shadows:
	// each one that casts renders its own virtual shadow pages, which put the packaged village over 16.7 ms
	if (const TSharedPtr<FJsonObject>* Local; Root->TryGetObjectField(TEXT("LocalLights"), Local))
		for (TActorIterator<AActor> It(World); It; ++It)
			for (UActorComponent* C : It->GetComponents())
				if (ULocalLightComponent* L = Cast<ULocalLightComponent>(C))
				{
					Set += SetAll(L->GetClass(), L, *Local, TEXT("LocalLights"), Errors);
					L->MarkRenderStateDirty();
				}

	// the lights that ride Arin's lens and light only the fighters (channel 1): "Rim", "Fill", "Key" (LGCharacter.cpp),
	// each a light component's UPROPERTYs plus "Rotation" relative to the lens
	// ("CharLightsR10" goes on top under lg.R10: the Cinderwood's rim was a saturated orange (255, 150, 80) at 14
	// lux on the fighters' channel only, and Arin's skin, arms and face read glowing red-orange for all of Chapter III
	// while the snow round him stayed neutral; lg.R10Rim 0 leaves the round 9 rim for a before / after on one build)
	static IConsoleVariable* RimVar = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lg.R10Rim"), 1, TEXT("Round 10: a look's CharLightsR10 on top of its CharLights (1); 0 keeps round 9's lens-riding lights"), ECVF_Default);
	int32 RimOverride = 1;
	if (FParse::Value(LGLaunch::Line(), TEXT("devR10Rim="), RimOverride)) RimVar->Set(RimOverride, ECVF_SetByCommandline);
	for (const TCHAR* Field : { TEXT("CharLights"), TEXT("CharLightsR10") })
	{
		if (FCString::Strcmp(Field, TEXT("CharLightsR10")) == 0 && !(LGUE3::R10On() && RimVar->GetInt() != 0)) continue;
		if (const TSharedPtr<FJsonObject>* CL; Root->TryGetObjectField(Field, CL))
		if (ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
			for (const TPair<FString, TSharedPtr<FJsonValue>> It : (*CL)->Values)
			{
				const TSharedPtr<FJsonObject> Obj = It.Value->AsObject();
				ULightComponent* L = nullptr;
				for (UActorComponent* C : Arin->GetComponents())
					if (C->GetName() == It.Key + TEXT("Light")) L = Cast<ULightComponent>(C);
				if (!L || !Obj.IsValid()) { Errors.Add(FString::Printf(TEXT("%s.%s: no such light"), Field, *It.Key)); continue; }
				Set += SetAll(L->GetClass(), L, Obj, Field, Errors);
				const TArray<TSharedPtr<FJsonValue>>* Rot;
				if (Obj->TryGetArrayField(TEXT("Rotation"), Rot) && Rot->Num() >= 2)
				{
					L->SetRelativeRotation(FRotator((*Rot)[0]->AsNumber(), (*Rot)[1]->AsNumber(), Rot->Num() > 2 ? (*Rot)[2]->AsNumber() : 0.0));
					++Set;
				}
				L->MarkRenderStateDirty();
			}
	}

	if (const TSharedPtr<FJsonObject>* Cam; Root->TryGetObjectField(TEXT("Camera"), Cam))
		if (const ALGCharacter* Arin = Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
			if (ULGCameraRig* Rig = Arin->GetCameraRig()) Set += SetAll(Rig->GetClass(), Rig, *Cam, TEXT("Camera"), Errors);

	UE_LOG(LogLastGod, Log, TEXT("Look: %d values from %s%s%s"), Set, *File, Errors.Num() ? TEXT("; problems: ") : TEXT(""), *FString::Join(Errors, TEXT("; ")));
	return Set;
}
