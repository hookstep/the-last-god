// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGPerf.h"
#include "LGCameraManager.h"
#include "LGFaceComponent.h"
#include "LGLivingFireRuntime.h"
#include "LastGod.h"
#include "LGSave.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGPace.h"
#include "LGCore/LGGraphics.h"
#include "LGCore/LGGraphicsPreset.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGCharacter.h"
#include "LGLaterOpen.h"
#include "LGEnemy.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGTouch.h"
#include "LGBenchmark.h"
#include "LGAutoPreset.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Scalability.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "GameFramework/Pawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/UObjectIterator.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#if PLATFORM_ANDROID
#include "Tasks/Task.h"
#include <atomic>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

// where the perf log's switch (PerfLog.on) and its files live. A Shipping Android build keeps Saved/ in the app's
// internal storage, which adb cannot read on a store-signed build; the gates use the external files folder
// (/sdcard/Android/data/<package>/files) there
static FString PerfDir()
{
#if PLATFORM_ANDROID
	return FString(FPlatformMisc::GamePersistentDownloadDir());
#else
	return FPaths::ProjectSavedDir();
#endif
}

void ULGPerfSubsystem::LogBody(const USkeletalMeshComponent* Mesh)
{
	const USkeletalMesh* Body = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Body) return;
	LoggedBodies.Add(Body->GetName());
	FString Out = FString::Printf(TEXT("%.0f s %s: bones %d, LOD shown %d, min LOD %d, CPU skin %d"), Clock, *Body->GetName(), Body->GetRefSkeleton().GetNum(),
		Mesh->GetPredictedLODLevel(), Mesh->ComputeMinLOD(), Mesh->ShouldCPUSkin() ? 1 : 0);
	if (const FSkeletalMeshRenderData* RD = const_cast<USkeletalMesh*>(Body)->GetResourceForRendering())
		for (int32 L = 0; L < RD->LODRenderData.Num(); ++L)
		{
			const FSkeletalMeshLODRenderData& LOD = RD->LODRenderData[L];
			int32 MaxBones = 0, MaxInf = 0, Cloth = 0, Off = 0;
			FString Per;
			for (const FSkelMeshRenderSection& Sec : LOD.RenderSections)
			{
				MaxBones = FMath::Max(MaxBones, Sec.BoneMap.Num());
				MaxInf = FMath::Max(MaxInf, Sec.MaxBoneInfluences);
				Cloth += Sec.HasClothingData() ? 1 : 0;
				Off += Sec.bDisabled ? 1 : 0;
				Per += FString::Printf(TEXT("%s%d"), Per.IsEmpty() ? TEXT("") : TEXT("/"), Sec.BoneMap.Num());
			}
			Out += FString::Printf(TEXT("\n  LOD%d: %d sections, bones per section %s (max %d), influences %d (buffer %u), 16-bit bone index %d, cloth sections %d, disabled %d, vertices %u"),
				L, LOD.RenderSections.Num(), *Per, MaxBones, MaxInf, LOD.GetVertexBufferMaxBoneInfluences(), LOD.DoesVertexBufferUse16BitBoneIndex() ? 1 : 0, Cloth, Off, LOD.GetNumVertices());
		}
	FFileHelper::SaveStringToFile(Out + TEXT("\n"), *FPaths::Combine(PerfDir(), TEXT("Perf-bodies.txt")), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

FString ULGPerfSubsystem::Dir() { return PerfDir(); }

void ULGPerfSubsystem::Note(const UObject* Context, const TCHAR* File, const FString& Line)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	const ULGPerfSubsystem* P = GI ? GI->GetSubsystem<ULGPerfSubsystem>() : nullptr;
	if (!P || !P->bLog) return;
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *FPaths::Combine(PerfDir(), File), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

void ULGPerfSubsystem::ProbeFoes(const UWorld* W, int32& FoesInView, int32& FoesDrawn, TArray<TPair<const ALGEnemy*, bool>>* OutSeen)
{
	FoesInView = FoesDrawn = 0;
	if (!W) return;
	const APlayerController* PC = W->GetFirstPlayerController();
	const ALGGameMode* GM = Cast<ALGGameMode>(W->GetAuthGameMode());
	if (!PC || !PC->PlayerCameraManager || !GM) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float Cos = FMath::Cos(FMath::DegreesToRadians(FMath::Min(80.f, PC->PlayerCameraManager->GetFOVAngle() * 0.5f)));
	for (const TObjectPtr<ALGEnemy>& E : GM->Foes)
	{
		if (!IsValid(E) || E->IsDead() || E->IsHidden()) continue;
		const FVector To = E->GetActorLocation() + FVector(0, 0, 90.f) - Eye;
		const double D = To.Size();
		if (D < 150.0 || D > 4000.0 || FVector::DotProduct(To / D, Fwd) < Cos) continue;
		bool bAnyShown = false, bDrawn = false;
		TInlineComponentArray<UPrimitiveComponent*> Parts(E.Get());
		for (const UPrimitiveComponent* Pc : Parts)
		{
			if (!Pc || !Pc->IsVisible() || Pc->bHiddenInGame || Pc->Bounds.SphereRadius < 20.f) continue;
			bAnyShown = true;
			bDrawn = bDrawn || Pc->WasRecentlyRendered(0.25f);
		}
		if (!bAnyShown) continue;
		++FoesInView;
		FoesDrawn += bDrawn ? 1 : 0;
		if (OutSeen) OutSeen->Emplace(E.Get(), bDrawn);
	}
}

void ULGPerfSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const TCHAR* C = LGLaunch::Line();
	bOn = PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(C, TEXT("devPerfTest"));
	const FString On = FPaths::Combine(PerfDir(), TEXT("PerfLog.on"));
#if !UE_BUILD_SHIPPING
	// QA: -devDropCaptures=<folder>[+<folder>...] removes a test's own folders under Saved/ (devicectl can copy from a phone but
	// not delete on it). Named folders only, never the saves or the settings.
	if (FString Drop; FParse::Value(C, TEXT("devDropCaptures="), Drop))
	{
		TArray<FString> Names;
		Drop.ParseIntoArray(Names, TEXT("+"));
		for (const FString& Name : Names)
		{
			const bool bOurs = Name.StartsWith(TEXT("Perf1222")) || Name == TEXT("Profiling/CSV");
			if (!bOurs || Name.Contains(TEXT(".."))) { UE_LOG(LogLastGod, Warning, TEXT("Perf: not a capture folder, kept: %s"), *Name); continue; }
			const bool bGone = IFileManager::Get().DeleteDirectory(*(FPaths::ProjectSavedDir() / Name), false, true);
			UE_LOG(LogLastGod, Log, TEXT("Perf: capture folder %s %s"), *Name, bGone ? TEXT("removed") : TEXT("not removed"));
		}
	}
#endif
	bLog = bOn && (FParse::Param(C, TEXT("devPerfLog")) || FPaths::FileExists(On));
	if (PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(C, TEXT("devPhoneCull")))
		MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULGPerfSubsystem::CullForPhone);
	// the lag card's warm-up starts again on every map (shaders compile, the governor settles)
	LagMapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULGPerfSubsystem::OnMapForLag);
#if !UE_BUILD_SHIPPING
	// QA: -devLagCardQA reads every window as 5 fps, so the card comes after the warm-up (a desktop needs -devPerfTest too)
	bLagQA = FParse::Param(C, TEXT("devLagCardQA"));
	// QA: -devPaceCycle=<seconds> goes through every size and rate, a change every so many seconds
	FParse::Value(C, TEXT("devPaceCycle="), CycleEvery);
#endif
	if (bLog)
	{
		LogPath = FPaths::Combine(PerfDir(), TEXT("Perf.csv"));
		FFileHelper::SaveStringToFile(TEXT("seconds,fps,step,thermal,screen_percent,play_pitch_min,roll_max,scene,game_ms,render_ms,gpu_ms,draws,prims_k,view_pitch_min,raw_roll_max,raw_pitch_min,scene_frames,scene_raw_pitch_min,scene_raw_roll_max,morph_ab,max_frame_ms,hitches_50ms,foes_in_view,foes_drawn,foe_bodies_in_view,foe_bodies_undrawn,pace,late_frames\n"), *LogPath);
		UE_LOG(LogLastGod, Log, TEXT("Perf: logging to %s"), *LogPath);
		// the device profile the selector picked, for the tier gate (a Shipping build logs nothing to logcat)
		FFileHelper::SaveStringToFile(UDeviceProfileManager::Get().GetActiveDeviceProfileName() + TEXT("\n"), *FPaths::Combine(PerfDir(), TEXT("Perf-profile.txt")));
	}
}

// (LGCore::PhoneDrawDistance): how small a prop is in the picture before a phone stops drawing it
static TAutoConsoleVariable<float> CVarCullShare(TEXT("lg.CullShare"), 2.f, TEXT("a prop is drawn until it stands under this share of the picture's height, per cent (set per device profile; 0: always drawn)"), ECVF_Default);

// (LGCore::UsedDrawDistance)
static TAutoConsoleVariable<int32> CVarCullKeepUsed(TEXT("lg.CullKeepUsed"), 1, TEXT("1: what Arin uses (chests, cairns, urns, puzzle pieces: every prop that is no plain mesh of the map) is drawn at least as far as in 1.0.48; 0: by its size in the picture alone"), ECVF_Default);

static float EngineViewScale()
{
	static const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
	return V ? V->GetFloat() : 1.f;
}

static float PropDrawDistance(const UStaticMeshComponent* C, float Share, float Scale)
{
	const float R = C->Bounds.SphereRadius, D = LGCore::PhoneDrawDistance(R, Share, Scale);
	return CVarCullKeepUsed.GetValueOnGameThread() != 0 && C->GetOwner() && !C->GetOwner()->IsA<AStaticMeshActor>() ? LGCore::UsedDrawDistance(R, D) : D;
}

void ULGPerfSubsystem::CullForPhone(UWorld* World)
{
	if (!World) return;
	const double T0 = FPlatformTime::Seconds();
	const float Share = CVarCullShare.GetValueOnGameThread(), Scale = CullScale > 0.f ? CullScale : EngineViewScale();
	int32 Shadowless = 0, Later = 0;
	Culled.Reset();
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (!C || C->GetWorld() != World || C->IsA<UInstancedStaticMeshComponent>()) continue;
		// (not on Arin or a foe: their blades and gear go where they go)
		if (const AActor* Ow = C->GetOwner(); !Ow || Ow->IsA<APawn>()) continue;
		// (a fire sets its own distances, ULGLivingFire::Stand: its tall tongues are drawn from anywhere. By their size they went
		// at 8 to 11 m on a weak phone, and whoever stands before the mountain gate looks at its ring from 12 m)
		if (C->ComponentHasTag(ULGLivingFire::StoryTag())) continue;
		const float R = C->Bounds.SphereRadius;
		const float D = PropDrawDistance(C, Share, Scale);
		// (LGCore::PhoneMeasures): what play shows, carries or lets grow later (the lamp in his hand, the temple's flames, the
		// flame on the gate's chain, a riddle's icicle) is not measured by how it stands now, nor by ApplyStep below. All of it can move;
		// what cannot is only put away for a while: a Continue in the drum yard finds the whole village hidden, 170 small props of it
		const bool bShown = C->Mobility != EComponentMobility::Movable || !(C->GetOwner()->IsHidden() || !C->GetVisibleFlag() || C->bHiddenInGame);
		if (D > 0.f && C->LDMaxDrawDistance <= 0.f)
		{
			if (LGCore::PhoneMeasures(R, bShown)) { C->SetCullDistance(D); Culled.Add(C); }
			else { C->SetCullDistance(LGCore::UsedDrawDistance(R, D)); ++Later; }
		}
		if (LGCore::PhoneShadowless(R, C->GetOwner()->IsA<ALGBreakable>()) && C->CastShadow) { C->SetCastShadow(false); ++Shadowless; }
	}
	UE_LOG(LogLastGod, Log, TEXT("Perf: %s: %d props given a phone draw distance (%.1f %% of the picture's height, view scale %.2f), %d that play shows later as far as what he uses, %d small ones cast no shadow (%.1f ms)"),
		*World->GetMapName(), Culled.Num(), Share, Scale, Later, Shadowless, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void ULGPerfSubsystem::Deinitialize()
{
	if (MapLoaded.IsValid()) FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
	if (LagMapLoaded.IsValid()) FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(LagMapLoaded);
	bOn = false;
	Super::Deinitialize();
}

TStatId ULGPerfSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULGPerfSubsystem, STATGROUP_Tickables);
}

void ULGPerfSubsystem::Reapply()
{
	// (Settings > Graphics' resolution and effects apply on a desktop too, where the governor is off)
	ApplyStep();
}

// the boss fights' resolution share on a fill-bound tier (set per device profile; 1 = as the rest of the game)
static TAutoConsoleVariable<float> CVarBossScreenScale(TEXT("lg.BossScreenScale"), 1.f, TEXT("the screen percentage multiplier while a boss fight is on (Android_LowEnd: 0.86)"), ECVF_Default);

// the same share all through play on the weakest phones (set in their profile; 1 = the size every other phone draws)
static TAutoConsoleVariable<float> CVarPlayScreenScale(TEXT("lg.PlayScreenScale"), 1.f, TEXT("the screen percentage multiplier all through play, never under 50 % (Android_LowEnd_MaliG5x: 0.86); a boss fight takes the smaller of this and lg.BossScreenScale"), ECVF_Default);

// (LGCore/LGPace.h): the size a phone starts from over 30 fps
static TAutoConsoleVariable<int32> CVarPaceSize(TEXT("lg.PaceSize"), LGCore::Pace::StartSize, TEXT("the screen percentage over 30 fps before any cut, 86 to 100 (set per device profile)"), ECVF_Default);

// (an iPhone 16 at heat 2: in Mardun's fight one step of the governor held the picture for 0.4 s, in the Thornwarden's
// the change from 60 to 30 took a quarter of a second). The engine answers a change of either of these two by building every
// object of the map anew, and for the first it also makes the pipelines of the other quality in the frame that wants them
// (UnrealEngine.cpp, ScalabilityCVarsSinkCallback). Both came along with the effects level, so every cut of it did that, and a
// change of rate did it twice. They stand where the settings put them now and no cut moves them; a cut is the size, the
// shadows, the particles and the distances. Set from code, so the engine's own table does not reach them any more; where a
// device profile names one itself (the weak Android tiers, at 0) it stays the profile's
static void HoldMapSwitches(int32 Effects)
{
	const FString Section = FString::Printf(TEXT("EffectsQuality@%d"), Effects);
	for (const TCHAR* Name : { TEXT("r.MaterialQualityLevel"), TEXT("r.DetailMode") })
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		int32 Want = 0;
		if (!V || !GConfig || !GConfig->GetInt(*Section, Name, Want, GScalabilityIni)) continue;
		const uint32 By = static_cast<uint32>(V->GetFlags()) & static_cast<uint32>(ECVF_SetByMask);
		const bool bOurs = By == static_cast<uint32>(ECVF_SetByCode);
		if (!bOurs && By > static_cast<uint32>(ECVF_SetByGameSetting)) continue; // (the profile's, or a test's)
		if (!bOurs || V->GetInt() != Want) V->Set(Want, ECVF_SetByCode);
	}
}

#if PLATFORM_ANDROID
// (LGCore/LGFightSize.h): 0: the older ladder alone, as on the iPhone
static TAutoConsoleVariable<int32> CVarFightSize(TEXT("lg.FightSize"), 1, TEXT("1: the governor goes on while the picture waits for the graphics chip, never back up within a fight, and keeps what a fight needed; 0: the older ladder"), ECVF_Default);
// (LGFightSize.h, Starts)
static TAutoConsoleVariable<int32> CVarStartStep(TEXT("lg.StartStep"), 0, TEXT("the governor's step a phone begins at while none was found on it yet (set per device profile; 0: the full size)"), ECVF_Default);
#endif

void ULGPerfSubsystem::ApplyStep()
{
	const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	// the player's rate, taken at once when it changed; Adaptive quality off holds it whatever the frames do
	if (LGCore::Pace::SetCeiling(Pace, ULGSaveSubsystem::FrameRateOf(Set)) || (Set && !Set->bAdaptive && LGCore::Pace::Release(Pace))) { Step = Bad = Good = 0; Memory = LGCore::GovernorMemory(); }
#if PLATFORM_ANDROID
	OwnSteps(Set);
#endif
	const int32 Use = Set && !Set->bAdaptive ? 0 : Step;
	LGCore::GovernorCut Cut = LGCore::GovernorCutAt(Use);
	// over 30 fps the size and the cuts are the pace's own; at 30 the governor's steps
	if (bOn && Pace.Rate > LGCore::Pace::SteadyRate)
	{
		const LGCore::Pace::FCut P = LGCore::Pace::CutAt(Pace.Size, CVarPaceSize.GetValueOnGameThread());
		Cut = { P.ScreenPercent, P.Shadows, P.Effects, P.Post, P.View, false };
	}
#if PLATFORM_ANDROID || PLATFORM_IOS
	// the last step holds a 60 fps phone at 30 until it cools.
	if (UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		const int32 Want = Cut.bForce30 ? static_cast<int32>(LGCore::PhoneFrameLimit) : Pace.Rate;
		const bool bLimit = !FMath::IsNearlyEqual(S->GetFrameRateLimit(), static_cast<float>(Want));
		// (asked for even when the saved limit is already that one: the display's pace is not saved, and with r.VSync on an
		// iPhone nobody has asked runs at its screen's own rate)
		ULGSaveSubsystem::ApplyFrameRate(S, Want);
		if (bLimit) S->ApplyNonResolutionSettings();
		PlayRate = Want;
	}
#endif
	// Settings > Graphics > Resolution scales the governor's percentage (LGCore::Graphics::ScreenPercent); on a
	// desktop the engine's own screen percentage is left alone until the player picks less than 100 %
	const int32 Res = Set ? LGCore::Graphics::SnapResolution(Set->ResolutionScale) : LGCore::Graphics::ResolutionDefault;
	bUserRes = bUserRes || Res < LGCore::Graphics::ResolutionDefault;
	if (bOn || bUserRes)
		if (IConsoleVariable* SP = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
		{
			const IConsoleVariable* BS = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.BossScreenScale"));
			const float Boss = LGCore::Graphics::BossScreenPercent(LGCore::Graphics::ScreenPercent(Cut.ScreenPercent, Res), bBossFight, BS ? BS->GetFloat() : 1.f);
			float Percent = LGCore::Graphics::PlayScreenPercent(LGCore::Graphics::ScreenPercent(Cut.ScreenPercent, Res), Boss, CVarPlayScreenScale.GetValueOnGameThread());
#if PLATFORM_ANDROID
			// (LGCore/LGFightSize.h): a step never draws fewer lines than a face and a blade need; the words and buttons are drawn at the screen's own size
			if (Use > 0 && CVarFightSize.GetValueOnGameThread() && GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
			{
				const float Full = LGCore::Graphics::PlayScreenPercent(LGCore::Graphics::ScreenPercent(100, Res), LGCore::Graphics::BossScreenPercent(LGCore::Graphics::ScreenPercent(100, Res), bBossFight, BS ? BS->GetFloat() : 1.f), CVarPlayScreenScale.GetValueOnGameThread());
				Percent = LGCore::FightSize::Percent(Full, Percent, GEngine->GameViewport->Viewport->GetSizeXY().Y);
			}
#endif
			SP->Set(Percent, ECVF_SetByCode);
		}
	// the level the settings chose, less the step's cut for shadows, effects and post-processing
	int32 Base = Set ? (Set->bQualityAuto && Saves ? Saves->GetDeviceQuality() : FMath::Clamp(Set->Quality, 0, 3)) : 1;
	// a player who picked HD or Ultra before this device's preset cap (lg.QualityCap) existed is held to it too
	int32 EffectsLevel = Set ? Set->EffectsLevel : LGCore::Graphics::EffectsAuto;
	if (Set && Set->GraphicsPreset >= 0)
		if (const IConsoleVariable* Cap = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.QualityCap")))
		{
			Base = FMath::Min(Base, FMath::Clamp(Cap->GetInt(), 0, 3));
			if (EffectsLevel != LGCore::Graphics::EffectsAuto) EffectsLevel = FMath::Min(EffectsLevel, FMath::Clamp(Cap->GetInt(), 0, 3));
		}
	Scalability::FQualityLevels L = Scalability::GetQualityLevels();
	L.ShadowQuality = FMath::Max(0, Base - Cut.Shadows);
	// (Settings > Graphics > Visual effects, Auto = the level above)
	L.EffectsQuality = LGCore::Graphics::EffectsQuality(EffectsLevel, Base, Cut.Effects);
	L.PostProcessQuality = FMath::Max(0, Base - Cut.Post);
	L.ViewDistanceQuality = FMath::Max(0, Base - Cut.View);
	if (bOn) HoldMapSwitches(LGCore::Graphics::EffectsQuality(EffectsLevel, Base, 0));
	Scalability::SetQualityLevels(L);
	// the props' distances are made for how far the engine draws without a cut (a cut then shortens them with everything
	// else); other Settings, another factor: this map's props get theirs again
	if (const float Scale = EngineViewScale(); Cut.View == 0 && !FMath::IsNearlyEqual(Scale, CullScale))
	{
		CullScale = Scale;
		const float Share = CVarCullShare.GetValueOnGameThread();
		for (const TWeakObjectPtr<UStaticMeshComponent>& C : Culled)
			if (C.IsValid()) C->SetCullDistance(PropDrawDistance(C.Get(), Share, CullScale));
	}
	// (settings applied from the menu itself: play's rate is noted above, the menu's stays on the screen)
	if (bMenuRate) HoldMenuRate();
}

#if PLATFORM_ANDROID
// (LGCore/LGFightSize.h): the steps found are kept in Saved/GovernorSteps.txt, beside the graphics choice, for the phone and the choice they
// were found with; another choice begins at its own full size again, or at lg.StartStep. (A benchmark and -devFreshSteps neither read nor write it)
static FString GovernorStepsFile() { return FPaths::ProjectSavedDir() / TEXT("GovernorSteps.txt"); }

void ULGPerfSubsystem::OwnSteps(const ULGSettingsSave* Set)
{
	if (!Set || !CVarFightSize.GetValueOnGameThread()) return;
	const FString For = FString::Printf(TEXT("%s/%d/%d/%d/%d"), *FPlatformMisc::GetDeviceMakeAndModel().Replace(TEXT(" "), TEXT("_")), static_cast<int32>(Set->GraphicsPreset), Set->bQualityAuto ? -1 : static_cast<int32>(Set->Quality),
		static_cast<int32>(LGCore::Graphics::SnapResolution(Set->ResolutionScale)), static_cast<int32>(Set->EffectsLevel));
	if (For == StepsFor) return;
	StepsFor = For;
	const bool bIn = Found.bIn;
	Found = LGCore::FightSize::FState();
	Found.bIn = bIn;
	FString Text;
	const bool bKept = !LGBench::Active() && !FParse::Param(LGLaunch::Line(), TEXT("devFreshSteps")) && FFileHelper::LoadFileToString(Text, *GovernorStepsFile())
		&& LGCore::FightSize::Read(Found, TCHAR_TO_UTF8(*Text), TCHAR_TO_UTF8(*For));
	if (bKept) UE_LOG(LogLastGod, Log, TEXT("Perf: the steps of the last start: walk %d, fight %d"), Found.Walk, Found.Fight);
	// (a benchmark begins at the full size, as every number we have)
	if (!bKept && !LGBench::Active()) LGCore::FightSize::Starts(Found, CVarStartStep.GetValueOnGameThread());
	StepsKept = FString(UTF8_TO_TCHAR(LGCore::FightSize::Kept(Found, TCHAR_TO_UTF8(*For)).c_str()));
	Step = Pace.Rate <= LGCore::Pace::SteadyRate && Set->bAdaptive && !bBenchHold ? Found.Walk : 0;
	Bad = Good = 0;
	Memory = LGCore::GovernorMemory();
}

void ULGPerfSubsystem::KeepSteps()
{
	const FString Now(UTF8_TO_TCHAR(LGCore::FightSize::Kept(Found, TCHAR_TO_UTF8(*StepsFor)).c_str()));
	if (Now == StepsKept || StepsFor.IsEmpty()) return;
	StepsKept = Now;
	UE_LOG(LogLastGod, Log, TEXT("Perf: steps found: walk %d, fight %d"), Found.Walk, Found.Fight);
	if (!LGBench::Active() && !FParse::Param(LGLaunch::Line(), TEXT("devFreshSteps"))) FFileHelper::SaveStringToFile(Now, *GovernorStepsFile());
}

// a fight: a foe within 25 m, or one of the two beasts; twice a second. Its first frame takes the step the last ones needed
void ULGPerfSubsystem::TickFight(double Dt)
{
	if ((FightCheck -= Dt) > 0.0 || !CVarFightSize.GetValueOnGameThread()) return;
	FightCheck = 0.5;
	const UWorld* World = GetGameInstance()->GetWorld();
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGDrumback* Yard = World ? ALGDrumback::Find(World) : nullptr;
	const bool bNear = Mode && !Mode->IsMenuBackdrop() && (Mode->AnyFoeAlive(static_cast<float>(LGCore::FightSize::NearCm)) || ALGDrakeFight::Get(World) || (Yard && !Yard->IsDone()) || ALGGameMode::GreatFightOn(World));
	FightGone = bNear ? 0.0 : FightGone + 0.5;
	if (bNear == Found.bIn || (Found.bIn && FightGone < LGCore::FightSize::GoneSeconds)) return;
	int32 Next = Step;
	if (bNear) Next = LGCore::FightSize::Begins(Found, Step);
	else LGCore::FightSize::Ends(Found);
	KeepSteps();
	const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (Next == Step || Pace.Rate > LGCore::Pace::SteadyRate || bBenchHold || (Set && !Set->bAdaptive)) return;
	UE_LOG(LogLastGod, Log, TEXT("Perf: step %d -> %d (a fight begins at what the last ones needed)"), Step, Next);
	Step = Next;
	Bad = Good = Frames = 0;
	Window = WindowGameMs = WindowRenderMs = WindowChipMs = 0.0;
	ApplyStep();
}
#endif

// (LGCore/LGPace.h, RateNow): only the frame limit and the display's interval, never the saved limit, the size or a
// quality level: those are what costs a hitch, and play finds them as it left them
static void SetRateOnly(int32 Rate, bool bScreen)
{
	if (GEngine && !FMath::IsNearlyEqual(GEngine->GetMaxFPS(), static_cast<float>(Rate))) GEngine->SetMaxFPS(static_cast<float>(Rate));
	if (bScreen) ULGSaveSubsystem::ApplyFrameRate(nullptr, Rate);
}

static bool PaceScreenAt(int32 Rate)
{
	std::vector<int> Hz;
	for (int32 H : ULGSaveSubsystem::DisplayHz()) Hz.push_back(H);
	return LGCore::Pace::PaceScreen(Hz, Rate);
}

void ULGPerfSubsystem::HoldMenuRate()
{
	SetRateOnly(LGCore::Pace::MenuRate, PaceScreenAt(PlayRate));
}

void ULGPerfSubsystem::TickMenuRate()
{
	if (!PLATFORM_ANDROID && !PLATFORM_IOS) return;
	LGCore::Pace::FMoment M;
	const UWorld* World = GetGameInstance()->GetWorld();
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ALGCharacter* Arin = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
	const ULGMenuWidget* Menus = Hud ? Hud->GetMenus() : nullptr;
	M.bTitle = Mode && Mode->IsMenuBackdrop();
	M.bMenu = Menus && Menus->IsOpen();
	M.bScene = Arin && Arin->IsCinematic();
	M.bFilm = GEngine && GEngine->GameViewport && GEngine->GameViewport->bDisableWorldRendering;
	M.bLoading = !Hud || Hud->IsLoadingGateUp();
	M.bMeasured = bBenchHold || LGBench::Active();
#if PLATFORM_ANDROID
	bLoadingCard = M.bLoading;
#endif
	const bool bHold = LGCore::Pace::RateNow(M, PlayRate) < PlayRate;
	if (bHold == bMenuRate) return;
	bMenuRate = bHold;
	if (bHold) HoldMenuRate();
	else SetRateOnly(PlayRate, PaceScreenAt(PlayRate));
	// (neither the pace nor the governor judges play by a menu's frames: the windows begin again on both sides)
	PaceSeconds = Window = 0.0;
	PaceFrames = PaceLate = Frames = 0;
	if (!bHold) PaceSettle = FMath::Max(PaceSettle, LGCore::Pace::MenuSettleSeconds);
	UE_LOG(LogLastGod, Log, TEXT("Perf: %s at %d fps (play at %d)"), bHold ? TEXT("a menu") : TEXT("play"), bHold ? LGCore::Pace::MenuRate : PlayRate, PlayRate);
}

void ULGPerfSubsystem::SetBenchHold(bool bHold)
{
	bBenchHold = bHold;
	if (bHold) HoldStill();
}

// (the benchmark's hold: step 0, and the pace at its own rate and first size)
void ULGPerfSubsystem::HoldStill()
{
	const bool bPaced = LGCore::Pace::Release(Pace);
	if (Step == 0 && !bPaced) return;
	Step = 0;
	ApplyStep();
}

// (LGCore/LGPace.h): a second at a time, how many frames came late at the rate the phone is paced at. A second that
// says nothing about the scene is not judged: a map's first seconds, the loading screen, a film, the benchmark
void ULGPerfSubsystem::TickPace(double Dt, int32 Thermal)
{
	++PaceFrames;
	if (Dt > LGCore::Pace::LateAfter(Pace.Rate)) { ++PaceLate; ++LogLate; }
	PaceSettle = FMath::Max(0.0, PaceSettle - Dt);
	if ((PaceSeconds += Dt) < 1.0) return;
	LGCore::Pace::FWindow W;
	W.Seconds = PaceSeconds;
	W.Frames = PaceFrames;
	W.Late = PaceLate;
	W.Thermal = Thermal;
	W.bHelped = Step > (Pace.bHeat ? LGCore::Pace::StepAfterHeat : 0);
	PaceSeconds = 0.0;
	PaceFrames = PaceLate = 0;
#if !UE_BUILD_SHIPPING
	if (CycleEvery > 0.0)
	{
		if (PaceSettle > 0.0 || Pace.Ceiling <= LGCore::Pace::SteadyRate || Clock < CycleNext) return;
		CycleNext = Clock + CycleEvery;
		const int32 WasRate = Pace.Rate, WasSize = Pace.Size;
		LGCore::Pace::Cycle(Pace, CycleStep++);
		SetPace(WasRate, WasSize, TEXT("the cycle"));
		return;
	}
#endif
	const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (PaceSettle > 0.0 || bBenchHold || (Set && !Set->bAdaptive)) return;
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->bDisableWorldRendering) return;
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr; Hud && Hud->IsLoadingGateUp()) return;
	const int32 Rate = Pace.Rate, Size = Pace.Size;
	if (LGCore::Pace::Feed(Pace, W)) SetPace(Rate, Size, *FString::Printf(TEXT("%d of the last %d frames late, thermal %d, falls %d"), W.Late, W.Frames, Thermal, Pace.Falls));
}

// (the pace has changed: at 30 the governor's own steps go on, from where the heat left it)
void ULGPerfSubsystem::SetPace(int32 WasRate, int32 WasSize, const TCHAR* Why)
{
	Step = Pace.Rate <= LGCore::Pace::SteadyRate && Pace.bHeat ? LGCore::Pace::StepAfterHeat : 0;
	Bad = Good = 0;
	Memory = LGCore::GovernorMemory();
	const double T0 = FPlatformTime::Seconds();
	ApplyStep();
	UE_LOG(LogLastGod, Log, TEXT("Perf: pace %d fps size %d -> %d fps size %d (%s; set in %.1f ms)"), WasRate, WasSize, Pace.Rate, Pace.Size, Why, (FPlatformTime::Seconds() - T0) * 1000.0);
}

// Android. The display pacer the engine uses (Swappy) times each frame by two small threads that wake with the screen;
// it nails each to one of the two fastest cores, where the game's own threads run at the same priority, so they woke
// late, took the lateness for a slower screen and paced to that. Its own switch for it is not read. Here they may run
// on any core, and before the game's threads; each needs a few microseconds a refresh. Swappy makes them again with the
// picture (a resume, another refresh rate), so the two are looked at every few seconds
#if PLATFORM_ANDROID
static TAutoConsoleVariable<int32> CVarPacerThreads(TEXT("lg.PacerThreads"), 1, TEXT("1: the display pacer's threads run on any core, ahead of the game's; 0: as the engine leaves them"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPacerAnew(TEXT("lg.PacerAnew"), 0, TEXT("1 (off by default): when the display's pacer holds finished pictures back, its threads are made anew, and the thread that hears the screen's refresh runs on any core and first too; 0: as in 1.0.49"), ECVF_Default);

namespace
{
	constexpr int32 PacerNice = -16; // (the game's own threads are at -10)
	std::atomic<int32> GPacerTid[2] = { 0, 0 };
	std::atomic<bool> GPacerScan{ false };
	std::atomic<bool> GPacerNew{ false }; // its threads have been made anew: the new ones are looked for at once
	LGCore::Pace::FHeld GHeld;            // (LGCore/LGPace.h; the game thread's alone)

	int32 CoresOf(int32 Tid)
	{
		cpu_set_t Set;
		CPU_ZERO(&Set);
		return sched_getaffinity(Tid, sizeof(Set), &Set) == 0 ? CPU_COUNT(&Set) : 0;
	}

	bool FreeAndRaise(int32 Tid)
	{
		cpu_set_t All;
		CPU_ZERO(&All);
		for (int32 C = 0; C < FMath::Min(FPlatformMisc::NumberOfCores(), static_cast<int32>(CPU_SETSIZE)); ++C) CPU_SET(C, &All);
		const bool bFree = sched_setaffinity(Tid, sizeof(All), &All) == 0;
		return setpriority(PRIO_PROCESS, Tid, PacerNice) == 0 && bFree;
	}

	// any change of this switch of the pacer's makes its two threads anew, with the refresh the system states (it is read
	// for nothing else). On the RHI thread, where the pacer is called and torn down
	void MakePacersAnew()
	{
		void* Lib = dlopen("libswappy.so", RTLD_NOW | RTLD_NOLOAD);
		if (!Lib) return;
		using FSet = void (*)(bool);
		using FGet = bool (*)();
		const FSet Set = reinterpret_cast<FSet>(dlsym(Lib, "SwappyGL_setUseAffinity"));
		const FGet Get = reinterpret_cast<FGet>(dlsym(Lib, "SwappyGL_getUseAffinity"));
		if (Set && Get)
		{
			Set(!Get());
			GPacerNew.store(true);
		}
		dlclose(Lib);
	}

	// every thread of ours by name, off the game thread (about 120 small files)
	void ScanPacers(bool bListener)
	{
		int32 Found = 0, Freed = 0, Raised = 0, Listeners = 0, Listener = 0;
		if (DIR* Dir = opendir("/proc/self/task"))
		{
			while (const dirent* E = readdir(Dir))
			{
				const int32 Tid = FCStringAnsi::Atoi(E->d_name);
				if (Tid <= 0) continue;
				char Path[64], Name[32] = {};
				FCStringAnsi::Snprintf(Path, sizeof(Path), "/proc/self/task/%d/comm", Tid);
				const int Fd = open(Path, O_RDONLY | O_CLOEXEC);
				if (Fd < 0) continue;
				const ssize_t N = read(Fd, Name, sizeof(Name) - 1);
				close(Fd);
				if (N <= 0) continue;
				// (the thread that hears the screen's refresh is held to the small cores, at an ordinary priority. The name the
				// pacer has for it is too long for the system, so it bears that of the thread that made it: one of the engine's own
				// names on fewer than all cores)
				if ((strncmp(Name, "RHI", 3) == 0 || strncmp(Name, "Render", 6) == 0 || strncmp(Name, "Game", 4) == 0) && CoresOf(Tid) < FPlatformMisc::NumberOfCores()) { ++Listeners; Listener = Tid; }
				// (named "Filter0" and "Filter1" by the pacer, each on one core)
				if (strncmp(Name, "Filter", 6) != 0 || Found >= 2) continue;
				cpu_set_t All;
				CPU_ZERO(&All);
				for (int32 C = 0; C < FMath::Min(FPlatformMisc::NumberOfCores(), static_cast<int32>(CPU_SETSIZE)); ++C) CPU_SET(C, &All);
				Freed += sched_setaffinity(Tid, sizeof(All), &All) == 0 ? 1 : 0;
				Raised += setpriority(PRIO_PROCESS, Tid, PacerNice) == 0 ? 1 : 0;
				GPacerTid[Found++].store(Tid);
			}
			closedir(Dir);
		}
		const bool bHears = bListener && Found > 0 && Listeners == 1 && FreeAndRaise(Listener);
		if (Found > 0) UE_LOG(LogLastGod, Log, TEXT("Perf: the display pacer's threads: %d found, %d let onto every core, %d raised; the one that hears the refresh: %d found%s"), Found, Freed, Raised, Listeners, bHears ? TEXT(", the same") : TEXT(""));
		GPacerScan.store(false);
	}
}

void ULGPerfSubsystem::TickPacers(double Dt)
{
	if (CVarPacerAnew.GetValueOnGameThread() != 0)
	{
		const double Busy = FMath::Max3(FPlatformTime::ToSeconds(GGameThreadTime), FPlatformTime::ToSeconds(GRenderThreadTime), FPlatformTime::ToSeconds(RHIGetGPUFrameCycles(0)));
		// (a phone that does not say what its GPU took is not judged)
		if (RHIGetGPUFrameCycles(0) > 0 && LGCore::Pace::FeedHeld(GHeld, Dt, bMenuRate ? LGCore::Pace::MenuRate : PlayRate, Busy))
		{
			if (GHeld.Times <= 20) UE_LOG(LogLastGod, Log, TEXT("Perf: the display's pacer held %d finished pictures (the last %.0f ms, its work %.0f): its threads made anew, time %d"), LGCore::Pace::HeldInARow, Dt * 1000.0, Busy * 1000.0, GHeld.Times);
			ENQUEUE_RENDER_COMMAND(LGPacersAnew)([](FRHICommandListImmediate& RHICmdList) { RHICmdList.EnqueueLambda(TEXT("LGPacersAnew"), [](FRHICommandListBase&) { MakePacersAnew(); }); });
		}
		if (GPacerNew.exchange(false)) { GPacerTid[0].store(0); GPacerTid[1].store(0); PacerCheck = 0.0; PacerWait = 2.0; }
	}
	if ((PacerCheck -= Dt) > 0.0 || GPacerScan.load() || CVarPacerThreads.GetValueOnGameThread() == 0) return;
	PacerCheck = 2.0;
	// (two threads that are still there and still free: nothing to do)
	if (GPacerTid[0].load() > 0 && GPacerTid[1].load() > 0 && CoresOf(GPacerTid[0].load()) > 1 && CoresOf(GPacerTid[1].load()) > 1) { PacerWait = 2.0; return; }
	GPacerTid[0].store(0);
	GPacerTid[1].store(0);
	// (a phone that has none is asked less and less often)
	PacerCheck = PacerWait;
	PacerWait = FMath::Min(PacerWait * 2.0, 60.0);
	GPacerScan.store(true);
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [bListener = CVarPacerAnew.GetValueOnGameThread() != 0] { ScanPacers(bListener); }, UE::Tasks::ETaskPriority::BackgroundNormal);
}
#else
void ULGPerfSubsystem::TickPacers(double) {}
#endif

// (not on a computer, but for the lag card's own check there)
static bool AutoPresetOn(bool bQA) { return PLATFORM_ANDROID || PLATFORM_IOS || bQA; }

void ULGPerfSubsystem::Tick(float DeltaTime)
{
	if (!bOn) return;
	// real time between frames (a paused game still draws its menus)
	const double Dt = FApp::GetDeltaTime();
	if (Dt <= 0.0 || Dt > 1.0) return;
	TickPacers(Dt);
	++Frames;
	++LogFrames;
	LogMaxMs = FMath::Max(LogMaxMs, Dt * 1000.0);
	if (Dt > 0.05) ++LogHitches;
	Window += Dt;
#if PLATFORM_ANDROID
	WindowGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
	WindowRenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	WindowChipMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
#endif
	LogWindow += Dt;
	Clock += Dt;
	// a boss fight on a fill-bound tier draws fewer pixels (shadows, effects, LODs and anti-aliasing changed nothing),
	// checked twice a second: a living boss within 35 m of Arin. and the two fights against a beast, which is no foe of
	// the loop below: the drake's from its first pass to the ride's end (its knight is a boss to the loop, but he is
	// dead before the ride, and the size would go back up in the middle), and the Drumback's until its gate is down
	if ((BossCheck -= Dt) <= 0.0)
	{
		BossCheck = 0.5;
		bool bFight = false;
		if (const IConsoleVariable* BS = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.BossScreenScale")); BS && BS->GetFloat() < 0.999f)
			if (const UWorld* W = GetGameInstance()->GetWorld())
			{
				const ALGDrumback* Yard = ALGDrumback::Find(W);
				bFight = ALGDrakeFight::Get(W) || (Yard && !Yard->IsDone()) || ALGGameMode::GreatFightOn(W); // (and the Wreckmaw's and a later boss's)
				if (const APlayerController* PC = W->GetFirstPlayerController(); !bFight && PC && PC->GetPawn())
					for (TActorIterator<ALGEnemy> It(W); It; ++It)
						if (It->IsBoss() && !It->IsDead() && FVector::DistSquared2D(It->GetActorLocation(), PC->GetPawn()->GetActorLocation()) < 3500.f * 3500.f) { bFight = true; break; }
			}
		// a boss who vanishes (a later boss riding the wind, the vanish strike) still counts, hidden or not, and the
		// fight ends only after 4 s with no living boss near, so the resolution and the scalability levels are not
		// reapplied mid-fight
		BossGone = bFight ? 0.0 : BossGone + 0.5;
		if (bFight != bBossFight && (bFight || BossGone >= 4.0)) { bBossFight = bFight; ApplyStep(); }
	}
	const int32 Thermal = static_cast<int32>(FPlatformMisc::GetDeviceThermalState());
	const int32 ThermalOrUnknown = Thermal >= 0 && Thermal <= 6 ? Thermal : -1;
	// the rate and the size are set on the first frame of every run, a bot's too (the settings are not applied there:
	// it ran at the engine's own 87 % while the governor counted from 100, so its first step down drew more)
	if (!bSized)
	{
		bSized = true;
		ApplyStep();
	}
	TickMenuRate();
	if (!bMenuRate) TickPace(Dt, ThermalOrUnknown);
	// the preset the game chose itself goes one lower on a phone that stays slow, behind a loading card or in the pause
	if (AutoPresetOn(bLagQA) && !bBenchHold && !LGBench::Active()) LGAutoPreset::Tick(GetGameInstance()->GetWorld(), Dt);
	// the FINAL view each frame, as the camera manager
	// cached it after every modifier and blend: the steepest pitch while the view is Arin's, the largest roll, any scene
	if (bLog)
		if (const UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
			if (const APlayerController* PC = W->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
			{
				const FRotator R = PC->PlayerCameraManager->GetCameraRotation();
				const bool bPlay = PC->PlayerCameraManager->GetViewTarget() == PC->GetPawn();
				if (bPlay) LogPitchMin = FMath::Min(LogPitchMin, static_cast<float>(FRotator::NormalizeAxis(R.Pitch)));
				else LogScene = true;
				// (every view's final pitch, a scene's included)
				LogViewPitchMin = FMath::Min(LogViewPitchMin, static_cast<float>(FRotator::NormalizeAxis(R.Pitch)));
				LogRollMax = FMath::Max(LogRollMax, FMath::Abs(static_cast<float>(FRotator::NormalizeAxis(R.Roll))));
			}
	// ("profile the opening": what each frame cost the game thread, the render thread and the GPU, as stat unit)
	if (bLog)
	{
		LogGameMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
		LogRenderMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		LogGpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		LogDraws += GNumDrawCallsRHI[0];
		LogPrims += GNumPrimitivesDrawnRHI[0];
	}
	if (bLog && LogWindow >= 1.0)
	{
		const float Fps = static_cast<float>(LogFrames / LogWindow);
		const IConsoleVariable* SP = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		const FString Pitch = LogPitchMin < 90.f ? FString::Printf(TEXT("%.1f"), LogPitchMin) : FString();
		const double N = FMath::Max<double>(1.0, LogFrames);
		// (the view as the engine and the scene cameras made it, before the camera manager's last word)
		float RawRoll = 0.f, RawPitch = 999.f, SceneRoll = 0.f, ScenePitch = 999.f;
		int32 SceneN = 0;
		if (const UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
			if (const APlayerController* PC = W->GetFirstPlayerController())
				if (ALGCameraManager* CM = Cast<ALGCameraManager>(PC->PlayerCameraManager)) { CM->TakeRaw(RawRoll, RawPitch); CM->TakeRawScene(SceneRoll, ScenePitch, SceneN); }
		const FString Opt = FString::Printf(TEXT("%s,%.1f,%s,%d,%s,%s,%d"), LogViewPitchMin < 90.f ? *FString::Printf(TEXT("%.1f"), LogViewPitchMin) : TEXT(""), RawRoll, RawPitch < 90.f ? *FString::Printf(TEXT("%.1f"), RawPitch) : TEXT(""),
			SceneN, SceneN ? *FString::Printf(TEXT("%.1f"), ScenePitch) : TEXT(""), SceneN ? *FString::Printf(TEXT("%.1f"), SceneRoll) : TEXT(""), ULGFaceComponent::MorphABState());
		// The living foes in front of the lens within 40 m, and how many of them the renderer drew in the last quarter
		// second (a foe the camera fades on purpose, every part hidden, is not counted). The enemies-visible gate fails when
		// a foe in view was not drawn.
		int32 FoesInView = 0, FoesDrawn = 0;
		TMap<FString, bool> BodyDrawn;
		TArray<TPair<const ALGEnemy*, bool>> Seen;
		ProbeFoes(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr, FoesInView, FoesDrawn, &Seen);
		for (const TPair<const ALGEnemy*, bool>& F : Seen)
		{
			// (the armoured Ashbound bodies unseen on the Mali-G57 while the drowned drew): per body, so the gate
			// names an archetype the renderer skips even when another foe in view is drawn
			const USkeletalMesh* Body = F.Key->GetMesh() ? F.Key->GetMesh()->GetSkeletalMeshAsset() : nullptr;
			bool& bBodyDrawn = BodyDrawn.FindOrAdd(Body ? Body->GetName() : FString(TEXT("none")), false);
			bBodyDrawn = bBodyDrawn || F.Value;
			if (Body && !LoggedBodies.Contains(Body->GetName())) LogBody(F.Key->GetMesh());
		}
		// a body counts as undrawn in this second when no foe wearing it was drawn
		FString BodiesInView, BodiesUndrawn;
		BodyDrawn.KeySort(TLess<FString>());
		for (const TPair<FString, bool>& B : BodyDrawn)
		{
			BodiesInView += (BodiesInView.IsEmpty() ? TEXT("") : TEXT("|")) + B.Key;
			if (!B.Value) BodiesUndrawn += (BodiesUndrawn.IsEmpty() ? TEXT("") : TEXT("|")) + B.Key;
		}
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.0f,%.1f,%d,%d,%.0f,%s,%.1f,%d,%.1f,%.1f,%.1f,%.0f,%.0f,%s,%.1f,%d,%d,%d,%s,%s,%d,%d\n"), Clock, Fps, Step, ThermalOrUnknown, SP ? SP->GetFloat() : -1.f, *Pitch, LogRollMax, LogScene ? 1 : 0,
			LogGameMs / N, LogRenderMs / N, LogGpuMs / N, LogDraws / N, LogPrims / N / 1000.0, *Opt, LogMaxMs, LogHitches, FoesInView, FoesDrawn, *BodiesInView, *BodiesUndrawn, bMenuRate ? LGCore::Pace::MenuRate : Pace.Rate, LogLate), *LogPath,
			FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
		LogGameMs = LogRenderMs = LogGpuMs = LogDraws = LogPrims = 0.0;
		LogMaxMs = 0.0;
		LogHitches = 0;
		LogLate = 0;
		LogPitchMin = 999.f;
		LogViewPitchMin = 999.f;
		LogRollMax = 0.f;
		LogScene = false;
		LogFrames = 0;
		LogWindow = 0.0;
	}
#if PLATFORM_ANDROID
	// what the loading card covers (the programs being made, half a minute on a weak phone's first start) and a map's first seconds are no
	// play: not counted
	if (bLoadingCard || PaceSettle > 0.0) { Frames = 0; Window = WindowGameMs = WindowRenderMs = WindowChipMs = 0.0; return; }
	if (!bMenuRate) TickFight(Dt);
#endif
	if (Window < 4.0) return;
	LastFps = static_cast<float>(Frames / Window);
#if PLATFORM_ANDROID
	const LGCore::FightSize::FWindow Seen{ LastFps, static_cast<double>(Pace.Rate), ThermalOrUnknown, WindowGameMs, WindowRenderMs, Window * 1000.0, WindowChipMs };
	WindowGameMs = WindowRenderMs = WindowChipMs = 0.0;
#endif
	Frames = 0;
	Window = 0.0;
	// the darshan's film draws no world (ULGDarshan::HideWorld), so its frame rate says nothing about the preset (on
	// the emulator the film's frames are copied on the CPU, and the lag card asked the moment it ended). Its windows are not
	// counted, no step is taken, and the first window after it starts the lag watch afresh, as a new map does
	const bool bFilm = GEngine && GEngine->GameViewport && GEngine->GameViewport->bDisableWorldRendering;
	if (bFilm) { bFilmHeld = true; return; }
	if (bFilmHeld) { bFilmHeld = false; LGCore::Preset::MapLoaded(Lag); return; }
	// (a menu held at 30 on a phone that plays faster is no slow game)
	if (bMenuRate) return;
	// (the benchmark measures each preset as it stands: no lag card, no step)
	if (bBenchHold || LGBench::Active()) { if (bBenchHold) { HoldStill(); return; } }
	else WatchLag(ThermalOrUnknown);
	const ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	const ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (Set && !Set->bAdaptive) { if (Step != 0) { Step = 0; ApplyStep(); } return; }
	// (over 30 fps the pace alone decides, TickPace)
	if (Pace.Rate > LGCore::Pace::SteadyRate) return;
	const double Target = Pace.Rate;
#if PLATFORM_ANDROID
	const bool bFightSize = CVarFightSize.GetValueOnGameThread() != 0;
	const int32 Next = bFightSize ? LGCore::FightSize::Feed(Found, Step, Seen, Bad, Good, Memory) : LGCore::GovernorStepGuarded(Step, LastFps, Target, ThermalOrUnknown, Bad, Good, Memory);
	if (bFightSize) KeepSteps();
#else
	const int32 Next = LGCore::GovernorStepGuarded(Step, LastFps, Target, ThermalOrUnknown, Bad, Good, Memory);
#endif
	if (Next != Step)
	{
		UE_LOG(LogLastGod, Log, TEXT("Perf: step %d -> %d (%.1f fps of %.0f, thermal %d%s)"), Step, Next, LastFps, Target, ThermalOrUnknown, Memory.bNoGain ? TEXT(", fewer pixels did not help") : TEXT(""));
		Step = Next;
		ApplyStep();
	}
}

void ULGPerfSubsystem::OnMapForLag(UWorld* World)
{
	(void)World;
	LGCore::Preset::MapLoaded(Lag);
	LGAutoPreset::MapLoaded();
	LGCore::Pace::MapLoaded(Pace);
	PaceSettle = LGCore::Pace::SettleSeconds;
}

// the lag card (LGCore/LGGraphicsPreset.h). The governor's own steps stay silent; when the frames sag for 24 s or the
// phone stays warm on a preset above Smooth, the card asks the player whether to take the next preset down. It waits for a
// calm moment: no menu up, no scene, no foe within 25 m, and not over the title screen
void ULGPerfSubsystem::WatchLag(int32 Thermal)
{
	ULGSaveSubsystem* Saves = GetGameInstance()->GetSubsystem<ULGSaveSubsystem>();
	ULGSettingsSave* Set = Saves ? Saves->GetSettings() : nullptr;
	if (!Set) return;
	// (LGCore/LGAutoPreset.h): a preset the game chose itself goes down by itself, unasked: slow frames bring the card only to
	// who picked by hand (no run of slow windows here), a warm phone to everybody as before
	const bool bOwn = AutoPresetOn(bLagQA) && LGAutoPreset::IsOwn(GetGameInstance()->GetWorld());
	if (AutoPresetOn(bLagQA)) LGAutoPreset::Window(4.0, bLagQA ? 5.0 : static_cast<double>(LastFps), Thermal);
	if (bOwn) Lag.Slow = 0;
	// (against the rate the phone is paced at: a steady 30 on a phone set to 60 is not a slow game)
	const double Fps = bLagQA ? 5.0 : static_cast<double>(LastFps);
	// (the preset as it looks here: a held HD is Balanced, and Smooth is what is under it)
	const LGCore::Preset::EPreset InUse = LGCore::Preset::ShownAs(LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()), ULGSaveSubsystem::PresetPhone());
	if (!LGCore::Preset::Feed(Lag, 4.0, Fps, Pace.Rate, Thermal, InUse, Set->LagCardsShown)) return;
	UWorld* World = GetGameInstance()->GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const ALGGameMode* Mode = World ? World->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGCharacter* Arin = PC ? Cast<ALGCharacter>(PC->GetPawn()) : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	ULGMenuWidget* Menus = Hud ? Hud->GetMenus() : nullptr;
	if (!Mode || !Arin || !Menus || Mode->IsMenuBackdrop() || Arin->IsCinematic() || Mode->AnyFoeAlive(2500.f) || ALGGameMode::GreatFightOn(World) || Menus->IsOpen()) return;
	// (the gate's 1.0.35 run: the card came up over Customize controls; and a new player is not interrupted before the
	// opening practice is done)
	if ((Hud->GetTouch() && Hud->GetTouch()->IsEditing()) || !Set->bTutorialDone || UGameplayStatics::IsGamePaused(World)) return;
	if (!Menus->OpenLagCard()) return;
	if (bOwn) LGAutoPreset::Asked();
	LGCore::Preset::Shown(Lag);
	++Set->LagCardsShown;
	Saves->SaveSettings();
	UE_LOG(LogLastGod, Log, TEXT("Graphics: lag card shown (%.1f fps of %.0f, thermal %d, card %d of %d)"), Fps, static_cast<double>(Pace.Rate), Thermal, Set->LagCardsShown, LGCore::Preset::MaxCards);
}
