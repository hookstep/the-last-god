// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Mahadev's open court behind the Vishnu hall, the Unreal side of LGCore/LGShiva.h (ULGMandir's members; the rules decide).
// The court is a level of its own, /Game/ShivaCourt/L_ShivaCourt (Scripts/build_shiva_court.py), streamed in over Chapter
// One's village while lg.ShivaCourt is on, which it is by default from 1.0.49. The figure is SM_Murti_Mahadev (Scripts/import_murti_mahadev.py), which may ship anywhere (the design notes beside its source); it replaced an older figure (SM_Murti_Shiva), whose folder /Game/ShivaCourt/Murti
// is gone from the tree and must never come back to the cook. DefaultGame.ini cooks L_ShivaCourt (chunk 0, installed with
// the app, as Chapter One's village is) and the folders loaded by path (/Game/ShivaCourt/Mahadev, /Game/ShivaCourt/Floor).
// 1.0.51: it is asked for when Veyr has fallen (BeginAltar -> AskShiva), kept hidden, and shown in the bow inside the Vishnu hall,
// whose roof and wall hide it (BringShiva; the rules are LGCore::Shiva::FComing); from a save behind the bow at once, as before.
// The courtyard's east gate waits for
// it, 8 s at most. A level that does not load (or never shows) leaves bShiva off: the east walk ends the chapter as before
// (LGCore::Shiva::ExitEndsChapter), so the player is never stranded, and the log says so in one plain line, whichever way it
// was (TellShiva). lg.ShivaCourtLevel points it elsewhere for that test, lg.ShivaCourtHold makes it late.
// Pieces it drives (actor tags): ShivaMurti (found, never moved: it only tells the HUD where the figure is), ShivaBell (the
// gate's two bells, swung when he first comes through). It also opens the east walk's north parapet where the lane leaves it,
// grows the play area by the lane and the court (LGCore::Shiva::GrowArea), and lets the hall's far line go behind the hall.
// The first morning (after the design film; the sunset  before it): LGShivaRt::FSky below swaps what stands
// round him by LGCore::Shiva::StageAt, at the lens's cuts only (tags ShivaSky, ShivaScene, ShivaAvenue, ShivaGate; the village's
// pieces hidden, never moved), turns the chapter's own sun, sky light, fog and air to the pale misty morning by OpenAt and Warm,
// and gives every one of them back when he goes back down the lane, the chapter goes on or the level goes. The brightness of the
// sky, the haze, the light through the trees and the diyas is MPC_ShivaSky's two numbers.
// In the bow, and on his way out from the cut onto the gate's lens to the black, nothing of the play is on the picture (HideHud
// while Shiva.Bare()); a build that is not for the stores reads it back every frame (TestShiva).
#include "LGMandirRuntime.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGBenchmark.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEventsRuntime.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGMusic.h"
#include "LGPlayBounds.h"
#include "LGRuleName.h"
#include "LGSave.h"
#include "LGSolid.h"
#include "LGTouch.h"
#include "LGTypes.h"
#include "Algo/Reverse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/Image.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Font.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"
#include "Sound/SoundBase.h"
#include "Animation/SkeletalMeshActor.h"

namespace LGShivaRt
{
	namespace LS = LGCore::Shiva;
	namespace SP = LGCore::Shiva::Plan;
	const TCHAR* LevelPathDefault = TEXT("/Game/ShivaCourt/L_ShivaCourt");
	float Smooth01(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	// ---- the morning over the court ----
	// the light, at the clouds just open (Open 1, Warm 0) and at the bow's height (Warm 1). The sun comes from the upper left and
	// before him, so his brow, nose, lips and chest are read; high enough that the shadow of the serpent's hood, at his
	// right shoulder, falls on the shoulder and never on his face. It is his, his garland's, the trishul's and Arin's alone: all
	// else of the court is in no lighting channel (build_shiva_court.py _shade_all_but)
	const FLinearColor SunCalm(1.f, 0.64f, 0.35f), SunWarm(1.f, 0.58f, 0.27f), SunNear(1.f, 0.53f, 0.255f);      // (gold from the first, as in the design film; at the held face the lit cheek is gold and its shaded side cool: ShadeNear)
	const FLinearColor ShadeColor(0.93f, 1.0f, 1.14f), ShadeNear(0.67f, 0.98f, 1.62f);      // (a light's own colour goes no higher than 1: what is over goes into its strength)
	struct FLight
	{
		double Az = SP::SunFromAz, El = SP::SunFromEl;              // degrees: 0 up the court, negative left
		float LuxCalm = 20.f, LuxWarm = 36.f;                       // (his stone is a dry middle grey: the sun carries the side it falls on, the level's soft light before him and the sky's the other, less than half as bright)
		float LuxNear = 57.f;                                       // at the held face, the whole picture closed by NearStop: hard light on dark stone, the sky no longer the brightest thing
		float Front = 1.f;                                          // the level's spot before him (tag ShivaFront), of what the level gives it
		// how far behind what shades it a surface still lies in the sun (LightComponent ShadowBias, the chapter's 0.5): a phone's shadow map left
		// a hand of sun on the hair behind his neck, on the shaded side the held face shows
		float Bias = 0.2f;
		float Mist = 1.f, Shade = 1.f, Stop = 0.f;                  // (lg.ShivaKnobs) of the mist's thickness, of the sky light, and added to the exposure
		FLinearColor SunC = SunCalm, SunW = SunWarm, SunN = SunNear, Cool = ShadeColor, CoolN = ShadeNear;
	};
	FLight Light;
	// a phone's renderer gives the sky light's colour to his shaded side as it is told (the other lays the caught dome's warm under it): the cool
	// of the held face made his whole head and the serpent blue-violet there. A stone-neutral shade for it, 0.88 as strong, and the sun a little over:
	// measured on the held face against the approved picture (lit cheek 149/110/76, far cheek 39/37/40, neck 40/32/30)
	const FLinearColor PhoneFaceSky(0.85f, 0.782f, 0.808f);
	constexpr float PhoneFaceLux = 62.f;
	// the court's standing lamps and all else of the mandir's brass in it: whole metal, which a phone's renderer has nothing but the pale sky to
	// mirror in, so they stood flat lemon yellow, like plastic. As the trishul is (M_ShivaDress: part metal, dark in its colour): dark warm brass
	struct FPhoneLook { const TCHAR* Material; const TCHAR* Number; float Value; FLinearColor Tone; bool bTone; };
	const FPhoneLook PhoneLooks[] = {
		{ TEXT("MI_MandirBrass"), TEXT("Metallic"), 0.12f, FLinearColor::Black, false },
		{ TEXT("MI_MandirBrass"), TEXT("Roughness"), 0.5f, FLinearColor::Black, false },
		{ TEXT("MI_MandirBrass"), TEXT("Tint"), 0.f, FLinearColor(0.19f, 0.09f, 0.022f), true },
	};
	int32 PutPhoneLooks(const UWorld* W, const ULevel* Own)
	{
		int32 Put = 0;
		if (!W || !Own || W->GetFeatureLevel() > ERHIFeatureLevel::ES3_1) return Put;
		for (AActor* A : Own->Actors)
		{
			if (!A) continue;
			TInlineComponentArray<UMeshComponent*> Parts(A);
			for (UMeshComponent* C : Parts)
				for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				{
					UMaterialInterface* Now = C->GetMaterial(I);
					if (!Now || Now->IsA<UMaterialInstanceDynamic>()) continue;
					UMaterialInstanceDynamic* Mine = nullptr;
					for (const FPhoneLook& L : PhoneLooks)
					{
						if (Now->GetName() != L.Material) continue;
						if (!Mine) { Mine = UMaterialInstanceDynamic::Create(Now, C); C->SetMaterial(I, Mine); ++Put; }
						if (L.bTone) Mine->SetVectorParameterValue(FName(L.Number), L.Tone); else Mine->SetScalarParameterValue(FName(L.Number), L.Value);
					}
				}
		}
		return Put;
	}
	FLight Built(const UWorld* W)
	{
		FLight L;
		if (W && W->GetFeatureLevel() <= ERHIFeatureLevel::ES3_1) { L.CoolN = PhoneFaceSky; L.LuxNear = PhoneFaceLux; }
		return L;
	}
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<FString> CVarShivaLight(TEXT("lg.ShivaLight"), TEXT(""),
		TEXT("Tests only: the light on Mahadev's figure, tried without a build (LGShivaRuntime.cpp FLight): the sun's azimuth, its height, its lux with the clouds open, at the bow's height and at the held face, then the front light over the level's own. Six numbers with _ between them; several such, with + between them, take turns of 12 frames from the bow's height on; empty: as built"));
	TArray<FLight> LightTries;
	int32 LightTurn = 0;
	static TAutoConsoleVariable<FString> CVarShivaKnobs(TEXT("lg.ShivaKnobs"), TEXT(""),
		TEXT("Tests only: the court's look tried without a build, for the walk's stills (LGMandirRuntime.cpp Tries): Material.Number~Value pairs parted by @, one try from the next by +; Value is a number or r/g/b. Az, El, Mist, Shade, Front, Stop, Bias, LuxWarm and LuxNear are the light's own (LGShivaRuntime.cpp FLight)"));
#endif
	constexpr float NearFront = 0.89f, NearShade = 2.33f;           // of the soft light before him and of the sky's, at the held face: one hard light then, the far side of his face dark but read
	const FLinearColor NearDim(0.74f, 0.64f, 0.50f);                // what is left of the morning behind him there (build_shiva_court.py NEAR_DIM): the wood in a warm shade, the light his
	constexpr float NearStop = -0.8f;                               // the exposure's bias at the held face, over the grade's own: closed slowly up the rise, open again at the cut from it
	constexpr float ShadeCalm = 0.87f, ShadeWarm = 0.96f;            // the sky light (it catches our own dome): his shaded side is the stone's own blue grey
	constexpr float AerialK = 0.f;
	// the chapter's fog stops 300 m from the lens (Content/Data/Look.json): from up the lane the nearest ridges, 280 m from the
	// sky's middle, came inside that a piece at a time, white before the dark ones behind them. It stops short of them all here
	constexpr float FogStopCm = 26500.f;
	// the mist: none between the lens and him from before the gate, a breath of it in the bow's far wide, more on all that stands
	// behind him; its colour is the painted sky's own foot (paint_shiva_sky.py MIST times build_shiva_court.py SKY_GAIN, and CALM of it
	// before the bow), so the ground runs into the sky without a line. One layer, no volume: a phone draws the same
	const FLinearColor MistWarm(0.7020f, 0.6377f, 0.5343f), MistCalm = MistWarm * 0.82f;
	constexpr float MistDensity = 0.10f, MistStartCm = 2150.f, MistMost = 0.75f;
	// the lights that follow the lens and lift Arin off the night (LGCharacter.cpp): of the chapter's, here, where he is a dark
	// figure before the pale morning
	constexpr float ArinRimK = 0.10f, ArinKeyK = 0.35f, ArinFillK = 0.60f;
	const FVector HimFrom(7500.0, -1300.0, 0.0);                    // Arin's place for the floors is told in metres from here (build_shiva_court.py HIM_FROM): a phone's material keeps it to the centimetre
	constexpr float WarmCatchUpS = 1.2f;                            // a skipped bow: the sky warms over this instead

	struct FSky
	{
		TWeakObjectPtr<UWorld> World;
		LS::EStage Stage = LS::EStage::Chapter;
		float Open = 0.f, Warm = 0.f;
		bool bBase = false;                                         // the chapter's own values are held, to be given back
		bool bFogShown = true;
		TWeakObjectPtr<UDirectionalLightComponent> Sun;
		TWeakObjectPtr<USkyLightComponent> Shade;
		TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
		TWeakObjectPtr<USkyAtmosphereComponent> Air;
		TWeakObjectPtr<UNiagaraComponent> Snow;
		TWeakObjectPtr<UNiagaraSystem> Kick, DustWas, Dust;         // the snow his feet kick up, the dust the chapter had in its place (none), and the paving's
		TWeakObjectPtr<UMaterialInterface> SunFunction;
		FRotator SunRot = FRotator::ZeroRotator;
		FLinearColor SunColor = FLinearColor::White, ShadeBase = FLinearColor::White, FogColor = FLinearColor::White, FogAir = FLinearColor::White;
		float SunLux = 0.f, SunBias = 0.f, ShadeLux = 0.f, FogDensity = 0.f, FogStop = 0.f, FogStart = 0.f, FogMost = 1.f, FogOver = 0.f, Aerial = 1.f;
		bool bFogVolume = false;
		TArray<TTuple<TWeakObjectPtr<ULightComponent>, float, float>> ArinLights;      // the light, the chapter's lux, what part of it here
		TWeakObjectPtr<APostProcessVolume> Grade;
		float GradeStop = 0.f, Near = 0.f;                          // the grade's own exposure; how near the lens is to his face (LS::FDarshan::Near)
		TWeakObjectPtr<UMaterialParameterCollection> Numbers;
		TArray<TWeakObjectPtr<AActor>> SkyPieces, ScenePieces, AvenuePieces, GatePieces, RackPieces;
		TArray<TPair<TWeakObjectPtr<ULightComponent>, float>> DiyaLights, FrontLights;
		TArray<TPair<TWeakObjectPtr<AActor>, LS::EStage>> Village;  // a piece of the map and the stage it is gone from
		TSet<TWeakObjectPtr<AActor>> Gone;                          // hidden by this, to be shown again
		TSet<TWeakObjectPtr<AActor>> Blind;                         // shown again by its own rule while it is gone (the mandir's flames): kept out by its parts
		TArray<TWeakObjectPtr<AActor>> Parapet;                     // the east walk's parapet, opened for the lane

		bool Hides(AActor* A) const { return A && Gone.Contains(A); }
		ULGFXSubsystem* FX() const { const UWorld* W = World.Get(); return W ? W->GetSubsystem<ULGFXSubsystem>() : nullptr; }
		void Find(UWorld* W, const ULevel* Own, const AActor* Arin);
		void Hold(bool bDusk, const FLinearColor& DuskFog);
		void Apply();
		void SetStage(LS::EStage S, const TArray<TWeakObjectPtr<AActor>>& ByLens);
		void Tick(UWorld* W, LS::EStage Want, float OpenTo, const LS::FDarshan& D, bool bDusk, const FLinearColor& DuskFog, const TArray<TWeakObjectPtr<AActor>>& ByLens, float Dt);
	};
	FSky Sky;
	// (LGMandirRuntime.cpp ApplyDusk) from the bow on the court stands in its morning: the mandir's dusk is not laid over it
	// (only in the map it was lit in: a new game in the same sitting has its dusk again)
	bool MorningStands() { return Sky.World.IsValid() && Sky.Stage >= LS::EStage::Lit; }

	// the stick and the look under a lens he does not turn himself (4 the east gate's, 1 the lane's, 5 the forecourt's, 3 the
	// court gate's): up on the stick is into the picture, taken at the cut (LS::FStickTurn), and a drag of the view turns
	// nothing, so the stick's way is never turned unseen
	struct FStick
	{
		int32 Lens = 0;
		bool bHeld = false;
		LS::FStickTurn Turn;
		void Tick(ALGCharacter* A, APlayerController* PC, int32 Now)
		{
			if (!A || !PC) return;
			if ((Now != 0) != bHeld) { bHeld = Now != 0; A->SetLookHeld(bHeld); }
			const FVector In = FRotator(0.f, A->GetMoveBasisYaw(), 0.f).UnrotateVector(A->GetWorldMoveInput());   // X up, Y right
			if (Now != Lens)
			{
				Lens = Now;
				Turn = LS::FStickTurn();
				if (Now) Turn.Cut(Now == 4 ? LS::HeadingDeg(SP::ExitLens) : Now == 5 ? SP::ForeHeadingDeg : Now == 3 ? SP::GateHeadingDeg : SP::LaneHeadingDeg, In.Y, In.X);
			}
			// (while EYE has the view the way he had is kept for him; it is taken once that is let go)
			if (Now == 0 || A->IsFreeLooking() || !Turn.Step(In.Y, In.X)) return;
			FRotator R = PC->GetControlRotation();
			R.Yaw = Turn.YawDeg;
			PC->SetControlRotation(R);
		}
	};
	FStick Stick;

	// loaded and not yet shown, what must be on no picture before FSky has found it: its sky (350 m round, seen out of the hall's
	// door), what stands there for the bow alone, and its own grade. (Behind the card nobody saw it in the frames between the two)
	void HideBeforeShown(const ULevel* Own)
	{
		if (!Own) return;
		static const FName Tags[] = { TEXT("ShivaSky"), TEXT("ShivaScene"), TEXT("ShivaRack"), TEXT("ShivaAvenue") };
		for (AActor* A : Own->Actors)
		{
			if (!A) continue;
			for (const FName& T : Tags) if (A->Tags.Contains(T)) { A->SetActorHiddenInGame(true); break; }
			if (APostProcessVolume* V = Cast<APostProcessVolume>(A)) V->BlendWeight = 0.f;
		}
	}

	// the play lens looks his way (wider than any screen's own field, so that a turn of the thumb does not catch it): his head stands over
	// the hall's roof, from the courtyard's gate on
	bool LensOnHim(const APlayerController* PC)
	{
		if (!PC || !PC->PlayerCameraManager) return false;
		const FVector To = LG::FromJs(SP::MurtiAt.X, SP::MurtiBaseY + SP::MurtiTall, SP::MurtiAt.Z) - PC->PlayerCameraManager->GetCameraLocation();
		return FVector::DotProduct(PC->PlayerCameraManager->GetCameraRotation().Vector(), To.GetSafeNormal()) > 0.42;   // 65 degrees either side
	}

	uint32 ProgramsLeft() { return FShaderPipelineCache::NumPrecompilesRemaining() + PipelineStateCache::NumActivePrecacheRequests(); }

#if !UE_BUILD_SHIPPING
	// what the watch saw from the blades laid to the black
	struct FDevotion
	{
		int32 Frames = 0, Bad = 0;
		float T = 0.f;
		double LensMoved = 0.0;
		FString First;
	};
	FDevotion Devotion;
	// what the watch saw of a phone's buttons: the frames with USE and pause alone, those with all of them, the wrong ones
	struct FButtons
	{
		int32 Few = 0, All = 0, Bad = 0;
		bool bFew = false;
		TSet<FName> Full;           // what stood before he came to the forecourt (USE apart: a new player has it only in reach)
		FString First;
	};
	FButtons Buttons;
	uint64 WordsDrawn = 0;      // the frame his words were last drawn in
	// lg.ShivaSkyTest's run (TestShiva)
	struct FSkyTest
	{
		TWeakObjectPtr<UWorld> World;
		int32 Part = 0;
		float T = 0.f;
		double Gone = 0.0;
		TArray<FVector2D> Way;      // JS x, f
		FString FarSky;
		double Sky = 9.0;           // the least of the frame open over the top of his hair on the approach's lens
		int32 Frames = 0;
	};
	FSkyTest SkyTest;
	// him carried along Way (JS x, f) to Gone metres from its start, on the ground under him; false once past its end
	bool Carry(ALGCharacter* A, const TArray<FVector2D>& Way, double Gone)
	{
		double Left = Gone;
		int32 K = 0;
		while (K + 2 < Way.Num() && Left > FVector2D::Distance(Way[K], Way[K + 1])) { Left -= FVector2D::Distance(Way[K], Way[K + 1]); ++K; }
		const double Len = FMath::Max(FVector2D::Distance(Way[K], Way[K + 1]), 1e-6);
		const FVector2D P = FMath::Lerp(Way[K], Way[K + 1], FMath::Clamp(Left / Len, 0.0, 1.0)), Dir = (Way[K + 1] - Way[K]) / Len;
		const double Half = A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0;
		FVector At = LG::FromJs(P.X, 0.0, SP::ZOf(P.Y));
		At.Z = A->GetActorLocation().Z;
		FHitResult Hit;
		if (A->GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 60.0), At - FVector(0.0, 0.0, 400.0), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(LGShivaCarry), false, A))) At.Z = Hit.ImpactPoint.Z + Half + 2.0;
		const FRotator Face(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.X, Dir.Y)), 0.f);
		LGSolid::Place(A, At, &Face, 60.f);
		return Left < Len;
	}
#endif

	// which stage a piece of the village's map is gone from: the canyon's closed north end and the chapter's own sky dome from
	// the lane on, everything but the mandir from the court on, the mandir with it once the gate's lens has him, which stands where
	// its hall is
	LS::EStage GoneFrom(const FString& Mesh, const FVector& O, const FVector& E)
	{
		const double X = O.Y / 100.0, F = SP::FOf(-O.X / 100.0), Hx = E.Y / 100.0, Hf = E.X / 100.0, Top = (O.Z + E.Z) / 100.0;
		if (Hx > 200.0 && Hf > 200.0) return LS::EStage::Way;
		bool bLand = LS::SoftOccluder(TCHAR_TO_UTF8(*Mesh));
		for (const TCHAR* Part : { TEXT("terrain"), TEXT("cliff"), TEXT("snow"), TEXT("rock"), TEXT("boulder"), TEXT("grass"), TEXT("ice"), TEXT("tundra") }) bLand = bLand || Mesh.Contains(Part);
		if (bLand && !Mesh.Contains(TEXT("terrain")) && F + Hf > SP::CourtF1 - 3.0 && Top > SP::FloorY + 3.0) return LS::EStage::Way;
		// (and every tree beyond the lane's top: he stands alone against the sky there)
		if (LS::SoftOccluder(TCHAR_TO_UTF8(*Mesh)) && F > SP::ForecourtF0) return LS::EStage::Way;
		// (and its west wall beside the hall and the forecourt: the way in looks along it, at the sun)
		if (bLand && !Mesh.Contains(TEXT("terrain")) && X < -8.0 && F + Hf > 20.0) return LS::EStage::Way;
		// (and the snow heaped along the lane's east side: the brightest thing in its lens, as the evening comes)
		if ((Mesh.Contains(TEXT("snow_pile")) || Mesh.Contains(TEXT("snow_hill"))) && X > SP::LaneX1 && X < SP::LaneX1 + 10.0 && F > SP::WalkNorthF && F < SP::CourtF0 + 4.0) return LS::EStage::Way;
		const bool bMandir = !bLand && X > -12.0 && X < 16.0 && F > -3.0 && F < SP::ForecourtF0 && FMath::Max(Hx, Hf) < 25.0;
		return bMandir ? LS::EStage::Gate : LS::EStage::Court;
	}

	// the game's own things that stand in the village (its lanterns on their posts, its cairns, its chests): a class of this module with
	// a mesh to see, and nobody who walks (a lantern's gallows and a cairn hung in the mist behind Arin as he stood up)
	bool GameThing(const AActor* A)
	{
		const UClass* C = A->GetClass();
		while (C && !C->IsNative()) C = C->GetSuperClass();
		return C && !A->IsA<APawn>() && C->GetOutermost()->GetName() == TEXT("/Script/LastGod") && A->FindComponentByClass<UMeshComponent>() != nullptr;
	}

	void FSky::Find(UWorld* W, const ULevel* Own, const AActor* Arin)
	{
		*this = FSky();
		World = W;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			AActor* A = *It;
			if (A->GetLevel() == Own)
			{
				if (A->Tags.Contains(FName(TEXT("ShivaSky")))) { SkyPieces.Add(A); A->SetActorHiddenInGame(true); }
				else if (A->Tags.Contains(FName(TEXT("ShivaScene")))) { ScenePieces.Add(A); A->SetActorHiddenInGame(true); }
				else if (A->Tags.Contains(FName(TEXT("ShivaRack")))) { RackPieces.Add(A); A->SetActorHiddenInGame(true); }
				else if (A->Tags.Contains(FName(TEXT("ShivaAvenue")))) { AvenuePieces.Add(A); A->SetActorHiddenInGame(true); }
				else if (A->Tags.Contains(FName(TEXT("ShivaGate"))) || A->Tags.Contains(FName(TEXT("ShivaBell")))) GatePieces.Add(A);
				if (A->Tags.Contains(FName(TEXT("ShivaDiyaLight"))))
					if (ULightComponent* L = A->FindComponentByClass<ULightComponent>()) { DiyaLights.Emplace(L, L->Intensity); L->SetIntensity(0.f); }
				if (A->Tags.Contains(FName(TEXT("ShivaFront")))) if (ULightComponent* L = A->FindComponentByClass<ULightComponent>()) FrontLights.Emplace(L, L->Intensity);
				if (APostProcessVolume* V = Cast<APostProcessVolume>(A)) { Grade = V; GradeStop = V->Settings.AutoExposureBias; V->BlendWeight = 0.f; }
				continue;
			}
			if (const ADirectionalLight* D = Cast<ADirectionalLight>(A)) { if (!Sun.IsValid()) Sun = Cast<UDirectionalLightComponent>(D->GetLightComponent()); continue; }
			if (const ASkyLight* D = Cast<ASkyLight>(A)) { if (!Shade.IsValid()) Shade = D->GetLightComponent(); continue; }
			if (const AExponentialHeightFog* D = Cast<AExponentialHeightFog>(A)) { if (!Fog.IsValid()) Fog = D->GetComponent(); continue; }
			if (const ASkyAtmosphere* D = Cast<ASkyAtmosphere>(A)) { if (!Air.IsValid()) Air = D->GetComponent(); continue; }
			if (A->GetLevel() != W->PersistentLevel) continue;
			const bool bLocalFog = A->GetClass()->GetName().Contains(TEXT("LocalFogVolume"));
			const bool bOurs = GameThing(A);
			if (!A->IsA<AStaticMeshActor>() && !A->IsA<ADecalActor>() && !A->IsA<ANiagaraActor>() && !A->IsA<ASkeletalMeshActor>() && !A->IsA<ALight>() && !bLocalFog && !bOurs) continue;
			FVector O = A->GetActorLocation(), E = FVector::ZeroVector;
			FString Mesh;
			if (bOurs) A->GetActorBounds(false, O, E);
			if (const AStaticMeshActor* Sm = Cast<AStaticMeshActor>(A))
			{
				Sm->GetActorBounds(false, O, E);
				if (const UStaticMeshComponent* C = Sm->GetStaticMeshComponent()) Mesh = GetNameSafe(C->GetStaticMesh());
			}
			Village.Emplace(A, A->IsA<ADecalActor>() || bLocalFog ? LS::EStage::Court : GoneFrom(Mesh, O, E));
		}
		if (Arin)
		{
			TInlineComponentArray<UNiagaraComponent*> Systems(Arin);
			for (UNiagaraComponent* C : Systems) if (C && C->GetAsset() && C->GetAsset()->GetName() == TEXT("NS_SnowFall")) Snow = C;
			TInlineComponentArray<UDirectionalLightComponent*> Own3(Arin);
			for (UDirectionalLightComponent* C : Own3)
			{
				const FString N = C->GetName();
				const float K = N == TEXT("RimLight") ? ArinRimK : N == TEXT("KeyLight") ? ArinKeyK : N == TEXT("FillLight") ? ArinFillK : -1.f;
				if (K >= 0.f) ArinLights.Emplace(C, 0.f, K);
			}
		}
		Numbers = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/ShivaCourt/Sky/MPC_ShivaSky.MPC_ShivaSky"));
		Light = Built(W);
#if !UE_BUILD_SHIPPING
		LightTries.Reset();
		LightTurn = 0;
		TArray<FString> Tries, Six;
		CVarShivaLight.GetValueOnGameThread().ParseIntoArray(Tries, TEXT("+"));
		for (const FString& T : Tries)
			if (T.ParseIntoArray(Six, TEXT("_")) == 6)
				LightTries.Add({ FCString::Atod(*Six[0]), FCString::Atod(*Six[1]), FCString::Atof(*Six[2]), FCString::Atof(*Six[3]), FCString::Atof(*Six[4]), FCString::Atof(*Six[5]) });
		if (LightTries.Num() > 0) Light = LightTries[0];
#endif
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: the light on him: the sun from %.0f degrees at %.0f up, %.0f to %.0f lux, %.0f at his face; %d front light x%.2f"),
			Light.Az, Light.El, Light.LuxCalm, Light.LuxWarm, Light.LuxNear, FrontLights.Num(), Light.Front);
		if (const int32 Brass = PutPhoneLooks(W, Own)) UE_LOG(LogLastGod, Log, TEXT("Shiva court: a phone's renderer: %d pieces of brass darkened"), Brass);
		int32 N[6] = {};
		for (const auto& V : Village) ++N[static_cast<int32>(V.Value)];
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: the morning: %d sky, %d scene, %d avenue and %d gate pieces, %d diya lights, grade %s, numbers %s; sun %s, sky light %s, fog %s, air %s; of the village %d go from the lane, %d from the court, %d for the gate's lens"),
			SkyPieces.Num(), ScenePieces.Num(), AvenuePieces.Num(), GatePieces.Num(), DiyaLights.Num(), Grade.IsValid() ? TEXT("found") : TEXT("MISSING"), Numbers.IsValid() ? TEXT("found") : TEXT("MISSING"),
			Sun.IsValid() ? TEXT("found") : TEXT("none"), Shade.IsValid() ? TEXT("found") : TEXT("none"), Fog.IsValid() ? TEXT("found") : TEXT("none"), Air.IsValid() ? TEXT("found") : TEXT("none"), N[1], N[2], N[3]);
	}

	// the chapter's own values, read as the clouds start to break (the mandir's dusk may still be fading out of the fog's colour then:
	// its own record of the colour is the chapter's)
	void FSky::Hold(bool bDusk, const FLinearColor& DuskFog)
	{
		if (const UDirectionalLightComponent* L = Sun.Get()) { SunRot = L->GetComponentRotation(); SunColor = L->GetLightColor(); SunLux = L->Intensity; SunBias = L->ShadowBias; SunFunction = L->LightFunctionMaterial.Get(); }
		if (const USkyLightComponent* L = Shade.Get()) { ShadeBase = L->GetLightColor(); ShadeLux = L->Intensity; }
		if (const UExponentialHeightFogComponent* L = Fog.Get())
		{
			FogColor = bDusk ? DuskFog : L->FogInscatteringLuminance;
			FogAir = L->SkyAtmosphereAmbientContributionColorScale;
			FogDensity = L->FogDensity; FogOver = L->SecondFogData.FogDensity; FogStart = L->StartDistance; FogMost = L->FogMaxOpacity; FogStop = L->FogCutoffDistance;
			bFogVolume = L->bEnableVolumetricFog; bFogShown = L->GetVisibleFlag();
		}
		for (auto& L : ArinLights) if (const ULightComponent* C = L.Get<0>().Get()) L.Get<1>() = C->Intensity;
		if (const USkyAtmosphereComponent* L = Air.Get()) Aerial = L->AerialPespectiveViewDistanceScale;
		Kick = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_SnowKick.NS_SnowKick"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (const ULGFXSubsystem* F = FX(); F && Kick.IsValid()) { UNiagaraSystem* Now = F->Ground(Kick.Get()); DustWas = Now == Kick.Get() ? nullptr : Now; }
		bBase = true;
	}

	void FSky::Apply()
	{
		const float K = Open;
#if !UE_BUILD_SHIPPING
		if (LightTries.Num() > 1 && Warm >= 0.999f)
		{
			const int32 I = LightTurn / 12 % LightTries.Num();
			if (LightTurn++ % 12 == 0) { UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: light %d"), I); }
			Light = LightTries[I];
		}
#endif
		if (bBase)
		{
			if (UDirectionalLightComponent* L = Sun.Get())
			{
				const FQuat To = FRotator(-Light.El, Light.Az + 180.0, 0.0).Quaternion();
				const FQuat Turn = K <= 0.f ? SunRot.Quaternion() : K >= 1.f ? To : FQuat::Slerp(SunRot.Quaternion(), To, K);
				if (!L->GetComponentQuat().Equals(Turn, 1e-6)) L->SetWorldRotation(Turn);
				L->SetLightColor(FMath::Lerp(SunColor, FMath::Lerp(FMath::Lerp(Light.SunC, Light.SunW, Warm), Light.SunN, Near), K));
				L->SetIntensity(FMath::Lerp(SunLux, FMath::Lerp(FMath::Lerp(Light.LuxCalm, Light.LuxWarm, Warm), Light.LuxNear, Near), K));
				L->SetShadowBias(K <= 0.f ? SunBias : FMath::Min(SunBias, Light.Bias));
				// (the chapter's drifting cloud shadows are the overcast's: not across his face)
				UMaterialInterface* Fn = K < 0.5f ? SunFunction.Get() : nullptr;
				if (L->LightFunctionMaterial != Fn) L->SetLightFunctionMaterial(Fn);
			}
			if (USkyLightComponent* L = Shade.Get())
			{
				const FLinearColor Cool = FMath::Lerp(Light.Cool, Light.CoolN, Near);
				const float Top = Cool.GetMax();
				L->SetLightColor(FMath::Lerp(ShadeBase, Cool / Top, K));
				L->SetIntensity(FMath::Lerp(ShadeLux, FMath::Lerp(ShadeCalm, ShadeWarm, Warm) * Light.Shade * FMath::Lerp(1.f, NearShade, Near) * Top, K));
			}
			if (UExponentialHeightFogComponent* L = Fog.Get())
			{
				L->SetFogInscatteringColor(FMath::Lerp(FogColor, FMath::Lerp(MistCalm, MistWarm, Warm) * FMath::Lerp(FLinearColor::White, NearDim, Near), K));
				L->SetSkyAtmosphereAmbientContributionColorScale(FMath::Lerp(FogAir, FLinearColor::Black, K));
				L->SetFogDensity(FMath::Lerp(FogDensity, MistDensity * Light.Mist, K));
				L->SetSecondFogDensity(FMath::Lerp(FogOver, 0.f, K));
				L->SetStartDistance(FMath::Lerp(FogStart, MistStartCm, K));
				L->SetFogMaxOpacity(FMath::Lerp(FogMost, MistMost, K));
				L->SetFogCutoffDistance(K <= 0.f ? FogStop : FogStop > 0.f ? FMath::Min(FogStop, FogStopCm) : FogStopCm);
			}
			if (USkyAtmosphereComponent* L = Air.Get()) L->SetAerialPespectiveViewDistanceScale(FMath::Lerp(Aerial, FMath::Min(Aerial, AerialK), K));
			for (const auto& L : ArinLights) if (ULightComponent* C = L.Get<0>().Get()) C->SetIntensity(L.Get<1>() * FMath::Lerp(1.f, L.Get<2>(), K));
		}
		if (APostProcessVolume* V = Grade.Get()) { V->BlendWeight = K; V->Settings.AutoExposureBias = GradeStop + NearStop * Near + Light.Stop; }
		for (const auto& L : DiyaLights) if (ULightComponent* C = L.Key.Get()) C->SetIntensity(L.Value * Warm);
		for (const auto& L : FrontLights) if (ULightComponent* C = L.Key.Get()) C->SetIntensity(L.Value * Light.Front * FMath::Lerp(1.f, NearFront, Near));
		UMaterialParameterCollection* P = Numbers.Get();
		if (UWorld* W = World.Get(); W && P)
		{
			UKismetMaterialLibrary::SetScalarParameterValue(W, P, TEXT("Open"), K);
			UKismetMaterialLibrary::SetScalarParameterValue(W, P, TEXT("Warm"), Warm);
			UKismetMaterialLibrary::SetScalarParameterValue(W, P, TEXT("Near"), Near);
			// (the floors are in no light's channel: they go dark under him by themselves)
			if (const APawn* A = UGameplayStatics::GetPlayerPawn(W, 0)) UKismetMaterialLibrary::SetVectorParameterValue(W, P, TEXT("Arin"), FLinearColor(FVector((A->GetActorLocation() - HimFrom) / 100.0)));
		}
	}

	void FSky::SetStage(LS::EStage S, const TArray<TWeakObjectPtr<AActor>>& ByLens)
	{
		Stage = S;
		for (const auto& A : SkyPieces) if (AActor* P = A.Get()) P->SetActorHiddenInGame(S == LS::EStage::Chapter);
		for (const auto& A : ScenePieces) if (AActor* P = A.Get()) P->SetActorHiddenInGame(S < LS::EStage::Lit);
		for (const auto& A : AvenuePieces) if (AActor* P = A.Get()) P->SetActorHiddenInGame(S < LS::EStage::Gate);
		for (const auto& A : GatePieces) if (AActor* P = A.Get()) P->SetActorHiddenInGame(S == LS::EStage::Scene);
		for (const auto& V : Village)
		{
			AActor* P = V.Key.Get();
			if (!P) continue;
			const bool bGo = S != LS::EStage::Chapter && S >= V.Value, bLens = ByLens.Contains(V.Key);
			// (one the way's lens has hidden is the lens's to show again: HideShivaOccluders leaves what this hides)
			if (bGo && !Gone.Contains(V.Key) && (!P->IsHidden() || bLens)) { Gone.Add(V.Key); P->SetActorHiddenInGame(true); }
			else if (!bGo && Gone.Remove(V.Key) > 0 && !bLens) P->SetActorHiddenInGame(false);
		}
		for (auto It = Blind.CreateIterator(); It; ++It)
		{
			const TPair<TWeakObjectPtr<AActor>, LS::EStage>* V = Village.FindByPredicate([&](const auto& X) { return X.Key == *It; });
			if (V && S != LS::EStage::Chapter && S >= V->Value) continue;
			if (AActor* P = It->Get()) if (P->GetRootComponent()) P->GetRootComponent()->SetVisibility(true, true);
			It.RemoveCurrent();
		}
		if (UNiagaraComponent* C = Snow.Get()) C->SetVisibility(S < LS::EStage::Court);
		// (his feet on swept stone: a little of its dust, never the chapter's snow. Our own; loaded with the court, ULGMandir::ShivaDust, so the cut up the lane loads nothing)
		if (ULGFXSubsystem* F = FX()) F->SetGroundDust(S == LS::EStage::Chapter ? DustWas.Get() : Dust.Get());
		// (the chapter's fog is the court's mist, its numbers in Apply; but without its volume, which a phone never has)
		if (UExponentialHeightFogComponent* L = Fog.Get(); L && bBase) L->SetVolumetricFog(bFogVolume && S == LS::EStage::Chapter);
		const TCHAR* Names[] = { TEXT("the chapter's own"), TEXT("the lane, the clouds breaking"), TEXT("the open court"), TEXT("the open court, the avenue up to its gate"), TEXT("the lit court"), TEXT("the bow") };
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: the sky is %s (%d of the village's pieces hidden)"), Names[static_cast<int32>(S)], Gone.Num());
	}

	void FSky::Tick(UWorld* W, LS::EStage Want, float OpenTo, const LS::FDarshan& D, bool bDusk, const FLinearColor& DuskFog, const TArray<TWeakObjectPtr<AActor>>& ByLens, float Dt)
	{
		if (World.Get() != W) return;
		if (Stage == LS::EStage::Chapter && Want == LS::EStage::Chapter) return;
		if (Stage == LS::EStage::Chapter) Hold(bDusk, DuskFog);
		Open = Want == LS::EStage::Chapter ? 0.f : OpenTo;
		Warm = Want == LS::EStage::Chapter ? 0.f : FMath::FInterpConstantTo(Warm, D.Warm(), Dt, 1.f / WarmCatchUpS);
		Near = Want == LS::EStage::Chapter ? 0.f : D.Near();
		if (Want != Stage) SetStage(Want, ByLens);
		for (const auto& A : RackPieces) if (AActor* P = A.Get()) P->SetActorHiddenInGame(!D.RacksStand());
		// the mandir's runtimes show their lit flames again every tick, whoever hid them: those go by their parts instead
		if (Stage != LS::EStage::Chapter)
			for (const auto& V : Village)
			{
				AActor* P = V.Key.Get();
				if (P && Stage >= V.Value && !P->IsHidden() && !Blind.Contains(V.Key) && P->GetRootComponent()) { Blind.Add(V.Key); P->GetRootComponent()->SetVisibility(false, true); }
			}
		Apply();
		if (Want == LS::EStage::Chapter)
		{
			bBase = false;
			// read back from the parts themselves, so a log says whether the village has its own sky again
			const UDirectionalLightComponent* L = Sun.Get();
			const USkyLightComponent* Sh = Shade.Get();
			const UExponentialHeightFogComponent* Fg = Fog.Get();
			const bool bWhole = Gone.Num() == 0 && Blind.Num() == 0 && (!L || (L->GetComponentRotation().Equals(SunRot, 0.05) && FMath::IsNearlyEqual(L->Intensity, SunLux, 0.01f) && L->ShadowBias == SunBias && L->LightFunctionMaterial.Get() == SunFunction.Get()))
				&& (!Sh || FMath::IsNearlyEqual(Sh->Intensity, ShadeLux, 0.01f)) && (!Fg || (FMath::IsNearlyEqual(Fg->FogDensity, FogDensity, 1e-4f) && FMath::IsNearlyEqual(Fg->FogCutoffDistance, FogStop, 1.f) && FMath::IsNearlyEqual(Fg->SecondFogData.FogDensity, FogOver, 1e-4f) && FMath::IsNearlyEqual(Fg->StartDistance, FogStart, 1.f)
					&& FMath::IsNearlyEqual(Fg->FogMaxOpacity, FogMost, 1e-3f) && Fg->FogInscatteringLuminance.Equals(FogColor, 1e-3f) && Fg->SkyAtmosphereAmbientContributionColorScale.Equals(FogAir, 1e-3f) && Fg->bEnableVolumetricFog == bFogVolume && Fg->GetVisibleFlag() == bFogShown))
				&& !ArinLights.ContainsByPredicate([](const auto& A) { const ULightComponent* C = A.template Get<0>().Get(); return C && !FMath::IsNearlyEqual(C->Intensity, A.template Get<1>(), 0.01f); })
				&& (!FX() || !Kick.IsValid() || FX()->Ground(Kick.Get()) == (DustWas.IsValid() ? DustWas.Get() : Kick.Get()));
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: the chapter's sky %s (sun %.2f lux at %s, sky light %.2f, fog %.4f)"), bWhole ? TEXT("given back whole") : TEXT("NOT given back whole"),
				L ? L->Intensity : 0.f, L ? *L->GetComponentRotation().ToCompactString() : TEXT("none"), Sh ? Sh->Intensity : 0.f, Fg ? Fg->FogDensity : 0.f);
		}
	}
}

// the figure, one soft reference: any static mesh path; the
// runtime puts it on the ShivaMurti actor and fits it to the plan (MurtiTall from its lotus to its topknot, on the plinth)
#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarShivaSkyTest(TEXT("lg.ShivaSkyTest"), 0,
	TEXT("Tests only (LGShivaRuntime.cpp TestShiva), once he is through the gate of Mahadev's court: 1 takes him all the way back into the Vishnu courtyard and in again, then up the court's side under the approach's lens; 2 unloads the court's level under him, then takes him out along the east walk; 3 stands him on the flags, his words and the prompt on the picture, while the window takes the shapes of a 16:9, 19.5:9, 16:10, 4:3 and 20:9 screen."));
#endif
static TAutoConsoleVariable<FString> CVarShivaMurtiMesh(TEXT("lg.ShivaMurtiMesh"), TEXT("/Game/ShivaCourt/Mahadev/SM_Murti_Mahadev.SM_Murti_Mahadev"),
	TEXT("Mahadev's figure in the court (a static mesh's path; LGShivaRuntime.cpp FitShivaMurti). Default: SM_Murti_Mahadev (Scripts/import_murti_mahadev.py)"));

// what else may be hidden from the lens on the way when it stands in its way (mesh name parts, comma separated; trees,
// firs and bushes always: LGCore::Shiva::SoftOccluder)
static TAutoConsoleVariable<FString> CVarShivaHideMeshes(TEXT("lg.ShivaHideMeshes"), TEXT("trunk,stump,log,bark,dead_tree,deadwood"),
	TEXT("Mesh name parts hidden from Mahadev's court's way lens while in its way (LGShivaRuntime.cpp HideShivaOccluders)"));

// rock set close beside the lane hidden for the walk's lens (the brown, streaked coastal cliff spire 4 m east of the
// lane read as a tree trunk filling a fifth of the frame; found by tracing the lens's frame edges); mesh name parts, comma separated
static TAutoConsoleVariable<FString> CVarShivaWayHide(TEXT("lg.ShivaWayHide"), TEXT("quarry_cliff,nordic_forest_cliff,huge_nordic_coastal_cliff,rocky_snow_pile"),
	TEXT("Mesh name parts of the village's pieces beside the lane hidden for Mahadev's court's walk lens (LGShivaRuntime.cpp ShivaWaySet)"));

static TAutoConsoleVariable<int32> CVarShivaCourt(TEXT("lg.ShivaCourt"), 1, TEXT("Mahadev's open court behind the Vishnu hall (LGShivaRuntime.cpp), streamed in over Chapter One's village. 1 (default, and for release from 1.0.49: the figure is our own SM_Murti_Mahadev): on, its bow ends the chapter. 0: not loaded, the east walk ends the chapter as before. -devShivaCourt on the command line turns it on too"));

static TAutoConsoleVariable<FString> CVarShivaCourtLevel(TEXT("lg.ShivaCourtLevel"), LGShivaRt::LevelPathDefault,
	TEXT("The court's level (LGShivaRuntime.cpp). A path that does not load leaves the court off and the east walk ends the chapter: the fallback's test"));

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<float> CVarShivaCourtHold(TEXT("lg.ShivaCourtHold"), 0.f,
	TEXT("Tests only: the court's level is held back this many seconds from the moment it is asked for (LGShivaRuntime.cpp BringShiva), as a slow phone would have it late. 5 and 20: in before the bow or in it; 200: the east gate waits its 8 s and the chapter ends without the court"));
#endif

bool ULGMandir::ShivaOn()
{
	return CVarShivaCourt.GetValueOnGameThread() != 0 || FParse::Param(LGLaunch::Line(), TEXT("devShivaCourt"));
}

LGCore::Shiva::FWorld ULGMandir::ShivaWorld() const
{
	LGCore::Shiva::FWorld W;
	const ALGCharacter* A = Arin();
	if (!A) return W;
	const FVector L = A->GetActorLocation();
	W.X = L.Y / 100.0;
	W.Z = -L.X / 100.0;
	W.YawDeg = A->GetActorRotation().Yaw;
	W.NearestFoeM = NearestFoeM();
	W.bHeld = MenuOpen() || (bAltar && Scene.Holds());
	W.bOpen = bMandir && bAltar && (Scene.Stage == LGCore::Mandir::EStage::BladesTaken || Yard.ExitPassable());
	return W;
}

bool ULGMandir::ShivaStands() const
{
	return ShivaMurti.IsValid() && ShivaLevel.IsValid() && ShivaLevel->IsLevelVisible();
}

// (asked by the touch layer after this frame's step, and on what is so now: the frame he is anywhere else, or the road goes on, or
// the level has gone, every button is back)
bool ULGMandir::TouchShows(const UWorld* W, FName Button)
{
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ULGMandir* M = Mode && Mode->GetChapter() == 1 ? Mode->FindMandir() : nullptr;
	return !M || !M->bShiva || M->bChapterOn || !M->ShivaStands() || LGCore::Shiva::TouchShows(M->Shiva, M->ShivaWorld(), LG::RuleWord(Button).c_str());
}

bool ULGMandir::QuietHud(const UWorld* W)
{
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ULGMandir* M = Mode && Mode->GetChapter() == 1 ? Mode->FindMandir() : nullptr;
	return M && M->bShiva && !M->bChapterOn && M->ShivaStands() && M->Shiva.Quiet(M->ShivaWorld());
}

bool ULGMandir::BenchCourtStands(ALGGameMode* Mode, ALGCharacter* A, bool& bBegun)
{
	ULGMandir* M = Mode ? const_cast<ULGMandir*>(Mode->FindMandir()) : nullptr;
	if (!M || !A || !M->bMandir || !M->bAltar) return false;
	namespace SP = LGCore::Shiva::Plan;
	namespace MP = LGCore::Mandir::Plan;
	if (!bBegun)
	{
		bBegun = true;
		LGCore::Mandir::FSaved Done;
		Done.Stage = static_cast<uint8>(LGCore::Mandir::EStage::BladesTaken);
		Done.Lamps = LGCore::Mandir::AllLamps;
		Done.bRewards = true;
		M->BeginAltar(Done, false, false);
		Mode->PlaceArinJs(MP::Court.X1 - 2.0, MP::ZOf(MP::ExitF), 90.0, true);
		return false;
	}
	if (!M->bShiva || !M->ShivaStands()) return false;
	if (SP::FOf(M->ShivaWorld().Z) < SP::ForecourtF0) { Mode->PlaceArinJs(SP::AxisX, SP::ZOf(SP::ForecourtF0 + 1.0), 0.0, true); return false; }
	return M->Shiva.bAxis && M->ShivaLensMode == 3;
}

int32 ULGMandir::PutShivaKnobs(int32 Try)
{
#if UE_BUILD_SHIPPING
	return 0;
#else
	using namespace LGShivaRt;
	TArray<FString> All, Pairs;
	CVarShivaKnobs.GetValueOnGameThread().ParseIntoArray(All, TEXT("+"));
	const ULevel* Own = ShivaMurti.IsValid() ? ShivaMurti->GetLevel() : nullptr;
	if (All.Num() == 0 || !Own) return 0;
	const TCHAR* Mark = TEXT("ShivaKnob");
	if (Try >= 1 && Try <= All.Num()) All[Try - 1].ParseIntoArray(Pairs, TEXT("@"));
	const FLight Told = LightTries.Num() > 0 ? LightTries[0] : Built(GetWorld());
	Light = Told;
	int32 Put = 0;
	for (AActor* A : Own->Actors)
	{
		if (!A) continue;
		TInlineComponentArray<UMeshComponent*> Parts(A);
		for (UMeshComponent* C : Parts)
			for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			{
				UMaterialInstanceDynamic* Mine = Cast<UMaterialInstanceDynamic>(C->GetMaterial(I));
				if (!Mine || !Mine->GetName().StartsWith(Mark)) continue;
				C->SetMaterial(I, Mine->Parent);
			}
	}
	PutPhoneLooks(GetWorld(), Own);      // (a try is laid over the phone's own brass, and that is back after it)
	for (const FString& P : Pairs)
	{
		FString Key, Value, Of, Name;
		if (!P.Split(TEXT("~"), &Key, &Value)) continue;
		float* Part = Key == TEXT("Mist") ? &Light.Mist : Key == TEXT("Shade") ? &Light.Shade : Key == TEXT("Stop") ? &Light.Stop : Key == TEXT("Bias") ? &Light.Bias : Key == TEXT("Front") ? &Light.Front : Key == TEXT("LuxWarm") ? &Light.LuxWarm : Key == TEXT("LuxNear") ? &Light.LuxNear : nullptr;
		if (Part) { *Part = FCString::Atof(*Value); ++Put; continue; }
		if (Key == TEXT("LuxCalm")) { Light.LuxCalm = FCString::Atof(*Value); ++Put; continue; }
		FLinearColor* Tone = Key == TEXT("SunC") ? &Light.SunC : Key == TEXT("SunW") ? &Light.SunW : Key == TEXT("SunN") ? &Light.SunN : Key == TEXT("Cool") ? &Light.Cool : Key == TEXT("CoolN") ? &Light.CoolN : nullptr;
		if (Tone)
		{
			TArray<FString> C;
			if (Value.ParseIntoArray(C, TEXT("/")) == 3) { *Tone = FLinearColor(FCString::Atof(*C[0]), FCString::Atof(*C[1]), FCString::Atof(*C[2])); ++Put; }
			continue;
		}
		if (Key == TEXT("Az") || Key == TEXT("El")) { (Key == TEXT("Az") ? Light.Az : Light.El) = FCString::Atod(*Value); ++Put; continue; }
		if (!Key.Split(TEXT("."), &Of, &Name)) continue;
		TArray<FString> Rgb;
		Value.ParseIntoArray(Rgb, TEXT("/"));
		for (AActor* A : Own->Actors)
		{
			if (!A) continue;
			TInlineComponentArray<UMeshComponent*> Parts(A);
			for (UMeshComponent* C : Parts)
				for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				{
					UMaterialInterface* Now = C->GetMaterial(I);
					if (!Now || !Now->GetBaseMaterial() || Now->GetBaseMaterial()->GetName() != Of) continue;
					UMaterialInstanceDynamic* Mine = Cast<UMaterialInstanceDynamic>(Now);
					if (!Mine || !Mine->GetName().StartsWith(Mark))
					{
						// (one made at run time, the phone's brass, can be nobody's parent: the try stands on what it stands on and takes its numbers over)
						UMaterialInstanceDynamic* Under = Mine;
						Mine = UMaterialInstanceDynamic::Create(Under ? Under->Parent.Get() : Now, C, MakeUniqueObjectName(C, UMaterialInstanceDynamic::StaticClass(), Mark));
						if (Under) Mine->CopyParameterOverrides(Under);
						C->SetMaterial(I, Mine);
					}
					if (Rgb.Num() == 3) Mine->SetVectorParameterValue(FName(*Name), FLinearColor(FCString::Atof(*Rgb[0]), FCString::Atof(*Rgb[1]), FCString::Atof(*Rgb[2])));
					else Mine->SetScalarParameterValue(FName(*Name), FCString::Atof(*Value));
					++Put;
				}
		}
	}
	UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: knobs %d of %d (%s), put on %d"), Try, All.Num(), Try >= 1 && Try <= All.Num() ? *All[Try - 1] : TEXT("none"), Put);
	return All.Num();
#endif
}

void ULGMandir::BenchCourt(ALGGameMode* Mode, ALGCharacter* A, int32& Step)
{
	const ULGMandir* M = Mode ? Mode->FindMandir() : nullptr;
	if (!M || !A || !M->ShivaStands()) return;
	namespace SP = LGCore::Shiva::Plan;
	const double Left = SP::BowF - SP::FOf(M->ShivaWorld().Z);
	if (Step == 0)
	{
		// (the gate's lens looks up the court, so up the stick is on toward him)
		A->BotMove(FVector2D(0.0, Left > 0.2 ? 1.0 : 0.0));
		if (Left <= 0.2) { Step = 1; A->BotPress(TEXT("IA_Pull")); }
	}
	else if (Step == 1 && M->Shiva.Act != LGCore::Shiva::EAct::Walk) { Step = 2; A->BotRelease(TEXT("IA_Pull")); }
}

// the benchmark's walk from the last lamp to the lane (LGCore/LGBench.h Shrine): six lamps burn, he stands before the seventh. True once
// he does; the court's level is asked for as the capture begins (LGBench::HoldsCourt)
bool ULGMandir::BenchShrineStands(ALGGameMode* Mode, ALGCharacter* A, bool& bBegun)
{
	ULGMandir* M = Mode ? const_cast<ULGMandir*>(Mode->FindMandir()) : nullptr;
	if (!M || !A || !M->bMandir || !M->bAltar) return false;
	namespace MP = LGCore::Mandir::Plan;
	if (!bBegun)
	{
		bBegun = true;
		LGCore::Mandir::FSaved Six;
		Six.Stage = static_cast<uint8>(LGCore::Mandir::EStage::Carrying);
		Six.Lamps = static_cast<uint8>(LGCore::Mandir::AllLamps & ~(1u << LGCore::Mandir::Lamp::C7));
		M->BeginAltar(Six, false, false);
		Mode->PlaceArinJs(3.2, MP::ZOf(19.5), 0.0, true);
	}
	return M->Coming.How == LGCore::Shiva::FComing::EHow::Waits;
}

// a frame of it, as a player does it: the lamp, the bell, the doors, the blades laid, the bow and the voice, the blades taken up, the lit
// path, the east gate as soon as it opens, and up the lane. (The stops are the scripted walk's, LGMandirRuntime.cpp BuildMandirScript;
// that one is in no store build, and this is what a phone is measured with)
void ULGMandir::BenchShrine(ALGGameMode* Mode, ALGCharacter* A, int32& Step, float Dt)
{
	const ULGMandir* M = Mode ? Mode->FindMandir() : nullptr;
	APlayerController* PC = M && M->GetWorld() ? M->GetWorld()->GetFirstPlayerController() : nullptr;
	if (!M || !A || !PC) return;
	namespace MP = LGCore::Mandir::Plan;
	namespace SP = LGCore::Shiva::Plan;
	using EStage = LGCore::Mandir::EStage;
	using EAct = LGCore::Mandir::EAct;
	enum class EDo : uint8 { Go, Tap, Hold, Wait };
	struct FStop { EDo Do; double X, F; bool (*Done)(const ULGMandir*); const TCHAR* What; };
	constexpr double Lx = 0.5 * (SP::LaneX0 + SP::LaneX1);
	static const FStop Stops[] = {
		{ EDo::Go, 0.0, 21.4, nullptr, TEXT("to the last lamp") },
		{ EDo::Tap, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.LampLit(LGCore::Mandir::Lamp::C7) && H->Scene.Act == EAct::None; }, TEXT("the last lamp") },
		{ EDo::Go, 1.4, 21.4, nullptr, nullptr }, { EDo::Go, 1.4, 23.6, nullptr, nullptr }, { EDo::Go, 0.0, 24.6, nullptr, nullptr }, { EDo::Go, 0.0, 27.3, nullptr, TEXT("onto the porch") },
		{ EDo::Tap, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.DoorsFullyOpen(); }, TEXT("the bell, the doors") },
		{ EDo::Go, 0.0, 28.3, nullptr, nullptr },
		{ EDo::Tap, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.Stage == EStage::BladesLaid && H->Scene.Act == EAct::None; }, TEXT("the blades laid") },
		{ EDo::Go, 0.0, 28.9, nullptr, nullptr }, { EDo::Go, 0.0, MP::BowF, nullptr, TEXT("into the hall") },
		{ EDo::Hold, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.Act == EAct::BowSettle; }, TEXT("the bow's hold") },
		{ EDo::Wait, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.Complete() && H->Scene.Act == EAct::None; }, TEXT("the bow and the voice") },
		{ EDo::Go, 0.0, 29.9, nullptr, nullptr }, { EDo::Go, 0.0, 27.2, nullptr, nullptr },
		{ EDo::Wait, 0.0, 0.0, [](const ULGMandir* H) { return H->Scene.Stage == EStage::BladesTaken; }, TEXT("the blades taken up") },
		{ EDo::Go, 0.0, 24.6, nullptr, nullptr }, { EDo::Go, 1.4, 23.6, nullptr, nullptr }, { EDo::Go, 2.5, 21.0, nullptr, nullptr }, { EDo::Go, 2.5, MP::ExitF, nullptr, nullptr },
		{ EDo::Go, MP::Court.X1 - 0.7, MP::ExitF, nullptr, TEXT("along the lit path") },
		{ EDo::Wait, 0.0, 0.0, [](const ULGMandir* H) { return H->Yard.ExitOpen() >= 0.99f; }, TEXT("before the east gate") },
		{ EDo::Go, Lx, MP::ExitF, nullptr, TEXT("out of the gate") }, { EDo::Go, Lx, 33.0, nullptr, TEXT("up the lane") } };
	constexpr int32 NumStops = static_cast<int32>(UE_ARRAY_COUNT(Stops));
	constexpr float StopMost = 20.f, StandFirst = 0.4f;      // (he stands before he acts)
	static float T = 0.f, All = 0.f;
	if (Step == 0) { Step = 1; T = All = 0.f; }
	All += Dt;
	if (Step > NumStops) { A->BotMove(FVector2D::ZeroVector); return; }
	const FStop& S = Stops[Step - 1];
	bool bOver = false;
	if (S.Do == EDo::Go)
	{
		const FVector L = A->GetActorLocation();
		const FVector2D To(S.X - L.Y / 100.0, S.F - MP::FOf(-L.X / 100.0));       // JS x, f
		bOver = To.Size() < (Step < NumStops && Stops[Step].Do != EDo::Go ? 0.15 : 0.4);      // (close, where he acts next)
		// (the view turns to the way as a thumb turns it, and he runs into the picture)
		const double Want = FMath::RadiansToDegrees(FMath::Atan2(To.X, To.Y)), Yaw = PC->GetControlRotation().Yaw, Off = FMath::FindDeltaAngleDegrees(Yaw, Want);
		PC->SetControlRotation(FRotator(-8.0, Yaw + FMath::Clamp(Off, -200.0 * Dt, 200.0 * Dt), 0.0));
		A->BotMove(FVector2D(0.0, bOver || FMath::Abs(Off) > 60.0 ? 0.0 : To.Size() < 0.8 ? 0.45 : 1.0));
	}
	else
	{
		A->BotMove(FVector2D::ZeroVector);
		bOver = S.Done(M);
		if (S.Do != EDo::Wait && !bOver && T < StandFirst && T + Dt >= StandFirst) A->BotPress(TEXT("IA_Pull"));
		else if (S.Do != EDo::Wait && (bOver || (S.Do == EDo::Tap && T >= StandFirst))) A->BotRelease(TEXT("IA_Pull"));
	}
	T += Dt;
	if (!bOver && T < StopMost) return;
	if (!bOver)
	{
		UE_LOG(LogLastGod, Warning, TEXT("Bench: the shrine's walk: stop %d of %d NOT done in %.0f s, he goes on"), Step, NumStops, StopMost);
		A->BotRelease(TEXT("IA_Pull"));
		if (S.Do == EDo::Go) Mode->PlaceArinJs(S.X, MP::ZOf(S.F), PC->GetControlRotation().Yaw, true);
	}
	if (S.What) UE_LOG(LogLastGod, Log, TEXT("Bench: the shrine's walk: %s, %.1f s in, the court %s"), S.What, All, UTF8_TO_TCHAR(LGCore::Shiva::Tell(M->Coming.How)));
	A->BotMove(FVector2D::ZeroVector);
	T = 0.f;
	++Step;
}

// the stage after Veyr has begun, by whatever way (BeginAltar: walked to, from its checkpoint, a save behind the bow, a test's), or
// a step of it finds the level not asked for yet: once a map
void ULGMandir::AskShiva()
{
	UWorld* W = GetWorld();
	// (the benchmark's walk from the lamps asks as its capture begins)
	if (!W || !bMandir || !Mode.IsValid() || Mode->GetChapter() != 1 || LGBench::HoldsCourt()) return;
	if (!Coming.Ask(bAltar, ShivaOn())) return;
	ShivaAskedAt = W->GetRealTimeSeconds();
	ShivaLoadedIn = -1.f;
#if !UE_BUILD_SHIPPING
	if (const float Hold = CVarShivaCourtHold.GetValueOnGameThread(); Hold > 0.f)
	{
		ShivaHeldUntil = ShivaAskedAt + Hold;
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: asked for, held back %.1f s"), Hold);
		return;
	}
#endif
	LoadShiva();
}

void ULGMandir::LoadShiva()
{
	UWorld* W = GetWorld();
	ShivaHeldUntil = 0.0;
	bool bOk = false;
	const FString LevelPath = CVarShivaCourtLevel.GetValueOnGameThread();
	ULevelStreamingDynamic* L = ULevelStreamingDynamic::LoadLevelInstance(W, LevelPath, FVector::ZeroVector, FRotator::ZeroRotator, bOk);
	ShivaLevel = L;
	if (!bOk || !L) { Coming.End(LGCore::Shiva::FComing::EHow::NoLevel); TellShiva(LevelPath); return; }
	// (asked for shown, it stands that way in this call alone: the world looks at it in its own step)
	Coming.bShown = Coming.bAtOnce;
	L->SetShouldBeVisible(Coming.bShown);
	UE_LOG(LogLastGod, Log, TEXT("Shiva court: lg.ShivaCourt on, streaming %s in (asked) %s"), *LevelPath, Coming.bAtOnce ? TEXT("from behind the bow, shown as soon as it is loaded") : TEXT("now that Veyr has fallen, hidden until the bow in the hall"));
}

// how it ended, once: in no case does the chapter go on without him and nobody is told
void ULGMandir::TellShiva(const FString& More)
{
	using EHow = LGCore::Shiva::FComing::EHow;
	if (Coming.How == ShivaTold) return;
	ShivaTold = Coming.How;
	const FString Why = UTF8_TO_TCHAR(LGCore::Shiva::Tell(Coming.How));
	switch (Coming.How)
	{
	case EHow::Waits: UE_LOG(LogLastGod, Log, TEXT("Shiva court: %s"), *Why); break;
	case EHow::Coming: case EHow::In: case EHow::Gone: break;        // (LoadShiva, SettleShiva and TickShiva have said it)
	default: UE_LOG(LogLastGod, Warning, TEXT("Shiva court: %s, the east walk ends the chapter without him (%s%s%.1f s after it was asked for, the way out waited %.1f s)"), *Why, *More, More.IsEmpty() ? TEXT("") : TEXT("; "),
		ShivaAskedAt > 0.0 && GetWorld() ? GetWorld()->GetRealTimeSeconds() - ShivaAskedAt : 0.0, Coming.WaitT);
	}
}

// the chapter's end has begun
void ULGMandir::TellShivaEnd() const
{
	if (Shiva.bBowed) { UE_LOG(LogLastGod, Log, TEXT("Shiva court: Chapter One ends after his bow before Mahadev")); return; }
	UE_LOG(LogLastGod, Warning, TEXT("Shiva court: Chapter One ends WITHOUT his bow before Mahadev: %s%s"), UTF8_TO_TCHAR(LGCore::Shiva::Tell(Coming.How)), Coming.How == LGCore::Shiva::FComing::EHow::In ? TEXT(", he went another way") : TEXT(""));
}

// one frame on the way to it: true once it is in, its pieces found, the parapet open. (Nothing here before Veyr has fallen: no
// scene of the chapter, its first one and the sword's making above all, has a frame of this in it)
bool ULGMandir::BringShiva(float Dt)
{
	using namespace LGShivaRt;
	using EHow = LS::FComing::EHow;
	UWorld* W = GetWorld();
	AskShiva();
	if ((Coming.How == EHow::Waits && !bAltar) || (Coming.WayReady() && ShivaTold == Coming.How && !bShivaHurry)) return false;
	const double Now = W->GetRealTimeSeconds();
	if (Coming.How == EHow::Coming && ShivaHeldUntil > 0.0 && Now >= ShivaHeldUntil) LoadShiva();
	ULevelStreamingDynamic* L = ShivaLevel.Get();
	if (Coming.How == EHow::Coming && ShivaHeldUntil <= 0.0 && (!L || L->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad)) Coming.End(EHow::Failed);
	const bool bLoaded = L && L->IsLevelLoaded(), bStands = L && L->IsLevelVisible();
	if (bLoaded && ShivaLoadedIn < 0.f)
	{
		ShivaLoadedIn = static_cast<float>(Now - ShivaAskedAt);
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: its level is loaded %.1f s after it was asked for%s, %u programs being built"), ShivaLoadedIn, bStands ? TEXT("") : TEXT(", hidden"), ProgramsLeft());
	}
	const LGCore::Mandir::FWorld MW = World();
	Coming.Step(Dt, Scene.Stage, MW.bHeld, bStands, !Yard.ExitPassable() || (MW.X > LGCore::Mandir::Plan::Court.X1 && SP::FOf(MW.Z) < SP::WalkNorthF));
	if (Coming.How == EHow::GaveUp && L) L->SetShouldBeVisible(false);   // (left there, never shown: to unload it is a full collection, a standstill on his last steps)
	TellShiva();
	// the bow's lens stands still: what is not loaded yet may take more of each picture now, and of no other
	if (AWorldSettings* S = W->GetWorldSettings())
		if (const bool bHurry = bAltar && ShivaHeldUntil <= 0.0 && Coming.Hurries(Scene.Act, Scene.T, bLoaded); bHurry != bShivaHurry) { bShivaHurry = bHurry; S->bHighPriorityLoadingLocal = bHurry; }
	if (Coming.How != EHow::Coming || !L) return false;
	if (!Coming.bShown && bAltar && (bLoaded || Coming.bAtOnce) && Coming.ShowNow(Scene.Stage, Scene.Act, Scene.T, LensOnHim(W->GetFirstPlayerController())))
	{
		Coming.bShown = true;
		HideBeforeShown(L->GetLoadedLevel());
		L->SetShouldBeVisible(true);
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: shown now, %.1f s after it was asked for (%s, act %d at %.1f s, the way out has waited %.1f s)"), Now - ShivaAskedAt, UTF8_TO_TCHAR(LGCore::Mandir::StageName(Scene.Stage)), static_cast<int32>(Scene.Act), Scene.T, Coming.WaitT);
	}
	if (!bStands) return false;
	// our own passes over the map's actors and trees, a third in each of three pictures (all in one they are a step of 0.1 to 0.2 s on a
	// weak phone); behind the card all at once, as before
	do SettleShiva(ShivaSettled++); while (Coming.bAtOnce && !bShiva && Coming.How == EHow::Coming);
	TellShiva();
	return bShiva;
}

// the level in and shown: its pieces and the sky's (0), the village's trees (1), the opening in the parapet, the grown play area and what
// stands before the walk's lens (2). bShiva last: until then nothing of the court is his, and the parapet and it open the way together
void ULGMandir::SettleShiva(int32 Third)
{
	using namespace LGShivaRt;
	UWorld* W = GetWorld();
	if (Third == 0)
	{
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (It->Tags.Contains(FName(TEXT("ShivaMurti")))) ShivaMurti = *It;
			else if (It->Tags.Contains(FName(TEXT("ShivaBell")))) ShivaBells.Emplace(*It, It->GetActorRotation());
			else if (It->Tags.Contains(FName(TEXT("ShivaLingam")))) ShivaLingam = *It;
		}
		if (!ShivaMurti.IsValid()) { UE_LOG(LogLastGod, Warning, TEXT("Shiva court: the level is in but has no ShivaMurti: left off")); ShivaLevel.Reset(); Coming.End(LS::FComing::EHow::Failed); return; }
		FitShivaMurti();
		Sky.Find(W, ShivaMurti->GetLevel(), Arin());
		ShivaDust = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_ShivaDust.NS_ShivaDust"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!ShivaDust) ShivaDust = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_SandKick.NS_SandKick"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		Sky.Dust = ShivaDust;
		Stick = FStick();
		const FString Take = UTF8_TO_TCHAR(LS::Line::Voice);
		ShivaSound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Take, *Take), nullptr, LOAD_Quiet | LOAD_NoWarn);
		return;
	}
	const ULevel* Own = ShivaMurti.IsValid() ? ShivaMurti->GetLevel() : nullptr;
	if (!Own) { Coming.End(LS::FComing::EHow::Failed); return; }
	if (Third == 1)
	{
		// the village's trees near the lane, the forecourt and the court (never the court's own pieces): hidden from the lens
		// while one stands in its way (HideShivaOccluders), the village map left as it is
		ShivaTrees.Reset();
		for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
		{
			if (It->GetLevel() == Own) continue;
			const UStaticMeshComponent* SMC = It->GetStaticMeshComponent();
			if (!SMC || !SMC->GetStaticMesh()) continue;
			const FVector O = It->GetActorLocation();
			const double X = O.Y / 100.0, F = SP::FOf(-O.X / 100.0);
			if (!(X > SP::CourtX0 - 6.0 && X < SP::LaneX1 + 8.0 && F > SP::WalkNorthF - 6.0 && F < SP::CourtF1 + 8.0)) continue;
			bool bSoft = LS::SoftOccluder(TCHAR_TO_UTF8(*SMC->GetStaticMesh()->GetName()));
			TArray<FString> Parts;
			CVarShivaHideMeshes.GetValueOnGameThread().ParseIntoArray(Parts, TEXT(","), true);
			for (const FString& Part : Parts) bSoft = bSoft || SMC->GetStaticMesh()->GetName().Contains(Part.TrimStartAndEnd());
			if (bSoft) ShivaTrees.Add(*It);
			if (X > SP::LaneX1 && X < SP::LaneX1 + 4.0 && F > SP::WalkNorthF && F < SP::ForecourtF1)
				UE_LOG(LogLastGod, Log, TEXT("Shiva court: by the lane: %s (%s) at x %.1f f %.1f%s"), *It->GetName(), *SMC->GetStaticMesh()->GetName(), X, F, bSoft ? TEXT(", watched") : TEXT(""));
		}
	}
	else if (Third == 2)
	{
		// the east walk's north parapet (Scripts/build_mandir.py MandirExitParapetR, x 9.8..15 at f 18.6..18.8): the court's
		// level stands its two ends either side of the lane; the whole one goes
		const FVector Want = LG::FromJs(12.4, 0.0, SP::ZOf(18.7));
		int32 Opened = 0;
		for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
		{
			if (It->GetLevel() != W->PersistentLevel) continue;
			FVector O, E;
			It->GetActorBounds(true, O, E);
			if (FMath::Abs(O.X - Want.X) < 25.0 && FMath::Abs(O.Y - Want.Y) < 40.0 && E.Y > 200.0 && E.Y < 340.0 && E.X < 30.0)
			{
				It->SetActorHiddenInGame(true);
				It->SetActorEnableCollision(false);
				Sky.Parapet.Add(*It);
				++Opened;
			}
		}
		// the play area grown by the lane, the forecourt and the court
		bool bGrown = false;
		if (ALGPlayBounds* PB = ALGPlayBounds::Get(W))
		{
			const TArray<TArray<FVector2D>>& Areas = PB->GetAreas();
			for (int32 K = 0; K < Areas.Num() && !bGrown && !PB->HasStandIn(); ++K)
			{
				std::vector<LS::FCorner> Map;
				for (const FVector2D& P : Areas[K]) Map.emplace_back(P.X, P.Y);
				const std::vector<LS::FCorner> G = LS::GrowArea(Map, &bGrown);
				if (!bGrown) continue;
				TArray<FVector2D> Poly;
				for (const LS::FCorner& C : G) Poly.Add(FVector2D(C.first, C.second));
				PB->Regrow(K, Poly);
			}
		}
		// everything else near the way (any kind, not the court's own, not the land or a cliff): logged once if it
		// stands in the lens's way, so what is there can be named and hidden (round 6)
		ShivaNear.Reset();
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (It->GetLevel() == Own || *It == Arin() || ShivaTrees.Contains(*It)) continue;
			FVector O, E;
			It->GetActorBounds(true, O, E);
			if (E.IsNearlyZero()) continue;
			const double X = O.Y / 100.0, F = SP::FOf(-O.X / 100.0);
			if (E.GetMax() > 2500.0 || (X > SP::LaneX0 - 8.0 && X < SP::LaneX1 + 10.0 && F > SP::WalkNorthF - 4.0 && F < SP::CourtF0 + 2.0)) ShivaNear.Add(*It);
		}
		// the trees in the way's lens anywhere up the lane (the lens as LGCore::Shiva::WayLens puts it, sampled every 0.5 m;
		// on the forecourt and in the court the village is gone)
		ShivaWaySet.Reset();
		{
			std::vector<std::pair<LS::FPoint, LS::FPoint>> Lines;
			const double Lx = 0.5 * (SP::LaneX0 + SP::LaneX1), Feet = SP::LaneFloorY;
			for (double F = SP::WalkNorthF; F <= SP::ForeInF; F += 0.5) { const LS::FLens L = LS::WayLens(Lx, Feet, SP::ZOf(F)); Lines.push_back({ L.At, { Lx, SP::ZOf(F), Feet + 1.5 } }); }
			Lines.push_back({ SP::ExitLens.At, { 10.5, SP::ZOf(17.5), Feet + 1.5 } });
			for (const TWeakObjectPtr<AActor>& Tr : ShivaTrees)
			{
				AActor* Ac = Tr.Get();
				if (!Ac) continue;
				FVector O, E;
				Ac->GetActorBounds(true, O, E);
				const LS::FBox Box = { { (O.Y - E.Y) / 100.0, (-O.X - E.X) / 100.0, (O.Z - E.Z) / 100.0 }, { (O.Y + E.Y) / 100.0, (-O.X + E.X) / 100.0, (O.Z + E.Z) / 100.0 } };
				for (const auto& Ln : Lines) if (LS::Occludes(Box, Ln.first, Ln.second, 2.5)) { ShivaWaySet.Add(Tr); break; }
			}
		}
		// the garland over the old way out, past the lane's mouth: it has no posts, and from up the lane and from the lane's own
		// lens it hangs in the air
		for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
		{
			const UStaticMeshComponent* SMC = It->GetStaticMeshComponent();
			const UStaticMesh* Mesh = SMC ? SMC->GetStaticMesh() : nullptr;
			if (!Mesh || It->GetLevel() == Own || !Mesh->GetName().Contains(TEXT("mandir_toran"))) continue;
			const FVector O = It->GetActorLocation();
			if (O.Y / 100.0 > SP::LaneX0 && FMath::Abs(SP::FOf(-O.X / 100.0) - LGCore::Mandir::Plan::ExitF) < 1.5) ShivaWaySet.Add(*It);
		}
		{
			TArray<FString> Parts;
			CVarShivaWayHide.GetValueOnGameThread().ParseIntoArray(Parts, TEXT(","), true);
			for (const TWeakObjectPtr<AActor>& N : ShivaNear)
			{
				AStaticMeshActor* Sm = Cast<AStaticMeshActor>(N.Get());
				const UStaticMesh* Mesh = Sm && Sm->GetStaticMeshComponent() ? Sm->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
				if (!Mesh) continue;
				FVector O, E;
				Sm->GetActorBounds(true, O, E);
				// its near side east of the lane, within 10 m of it, along the walk
				const double X = (O.Y - E.Y) / 100.0, F = SP::FOf(-O.X / 100.0), Fh = E.X / 100.0;
				if (X < SP::LaneX1 - 6.0 || X > SP::LaneX1 + 10.0 || F + Fh < SP::WalkNorthF || F - Fh > SP::ForecourtF1 || FMath::Max(E.X, E.Y) > 2500.0) continue;
				for (const FString& Part : Parts)
					if (Mesh->GetName().Contains(Part.TrimStartAndEnd()))
					{
						ShivaWaySet.Add(N);
						UE_LOG(LogLastGod, Log, TEXT("Shiva court: %s (%s) at x %.1f f %.1f hidden for the walk's lens"), *Sm->GetName(), *Mesh->GetName(), X, F);
						break;
					}
			}
		}
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: %d pieces hidden for the walk's lens"), ShivaWaySet.Num());
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: in (murti %s, %d bells); the east walk's parapet opened (%d), the play area %s; %d village trees watched for the lens"), *GetNameSafe(ShivaMurti.Get()),
			ShivaBells.Num(), Opened, bGrown ? TEXT("grown by the lane and the court") : TEXT("NOT grown (no east walk edge)"), ShivaTrees.Num());
		Coming.End(LS::FComing::EHow::In);
		bShiva = true;
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: %.1f s from the asking to here, %.1f of them until it was loaded; the way out waited %.1f s; %u programs being built"), W->GetRealTimeSeconds() - ShivaAskedAt, ShivaLoadedIn, Coming.WaitT, ProgramsLeft());
	}
}

void ULGMandir::TickShiva(float Dt)
{
	using namespace LGShivaRt;
	UWorld* W = GetWorld();
	if (!W || !bMandir || !Mode.IsValid()) return;
	TestShiva(Dt);
	// the lens and the look his own again, at once, and what the lens had hidden shown
	auto OwnLens = [this, W]()
	{
		APlayerController* PC = W->GetFirstPlayerController();
		ALGCharacter* A = Arin();
		if (PC && A && ShivaLens && PC->GetViewTarget() == ShivaLens)
		{
			PC->SetViewTarget(A);
			if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		ShivaLensMode = 0;
		ShivaApproachW = ShivaWayW = 0.f;
		HideShivaOccluders(FVector::ZeroVector, FVector::ZeroVector);
		Stick.Tick(A, PC, 0);
	};
	// the road on, begun when the screen is black. He is let go under it and before it: Chapter One's ending holds him and
	// takes the lens for its own film as it begins, and let go after that the film would lose both
	auto ToTheRoad = [this, W, &OwnLens]()
	{
		ShivaEndT = -1.f;
		if (bChapterOn || !Mode.IsValid()) return;
		bChapterOn = true;
		APlayerController* EndPC = W->GetFirstPlayerController();
		APlayerCameraManager* Cam = EndPC ? EndPC->PlayerCameraManager.Get() : nullptr;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: the bow and the way out: %d frames, %d with anything of the play over the picture%s; on the way out the gate's lens moved %.2f m; the road on under a screen %.2f black"),
			Devotion.Frames, Devotion.Bad, *Devotion.First, Devotion.LensMoved, Cam ? Cam->FadeAmount : 0.f);
#endif
		Shiva.LetGo();
		OwnLens();
		if (ALGCharacter* A = Arin()) { A->SetCinematic(false); A->SetLookHeld(false); }
		bHeldCine = false;
		Mode->BeginStage(ELGStage::Complete);
		if (Cam) Cam->StartCameraFade(1.f, 0.f, SP::EndRiseSeconds, FLinearColor::Black, false, false);
	};
	// (by the level itself: its actors, the figure too, can outlive it until the next collection)
	const bool bGone = bShiva && !ShivaStands();
	if (Mode->GetChapter() != 1 || bGone)
	{
		// the chapter has gone on in this map, or the court's level has gone: the chapter's own sky and village back
		Sky.Tick(W, LS::EStage::Chapter, 0.f, Shiva, false, FLinearColor::Black, ShivaHidden, Dt);
		TickShivaSound(Dt, LS::FHeard(), false);
		if (bGone)
		{
			const LS::FWorld Was = ShivaWorld();
			for (const TWeakObjectPtr<AActor>& A : Sky.Parapet) if (AActor* P = A.Get()) { P->SetActorHiddenInGame(false); P->SetActorEnableCollision(true); }
			Sky.Parapet.Reset();
			bShiva = false;
			Coming.Went();
			ShivaMurti.Reset();
			ShivaBells.Reset();
			Shiva = LS::FDarshan();
			ShivaSlideT = -1.f;
			OwnLens();
			UE_LOG(LogLastGod, Warning, TEXT("Shiva court: the level is gone: the chapter's sky is back and the east walk ends the chapter"));
			// he stood beyond the parapet, on ground the court had covered: back on the east walk, the road on before him
			if (ShivaEndT < 0.f && (LS::InCourt(Was.X, Was.Z) || LS::OnTheWay(Was.X, Was.Z))) Mode->PlaceArinJs(SP::WalkSpot.X, SP::WalkSpot.Z, 90.0, true);
			// (gone in the fade after the bow: the screen must not stay black)
			if (ShivaEndT >= 0.f) ToTheRoad();
		}
		return;
	}
	if (!bShiva && !BringShiva(Dt)) return;
	const LS::FWorld SW = ShivaWorld();
	Shiva.Step(Dt, SW);
	LS::EEvent E;
	while (Shiva.Pop(E)) OnShivaEvent(E);
	if (Shiva.bLineDue) SayShivaLine();
	if (!bOfferNow && (Shiva.Offered(SW) || Shiva.bHolding)) bOfferNow = true;
	// the step onto the flags as the bow begins (facing the figure), as the threshold's laying steps him onto its spot
	if (ALGCharacter* A = Arin())
		if (ShivaSlideT >= 0.f)
		{
			ShivaSlideT += Dt;
			const FVector To = LG::FromJs(SP::BowAt.X, 0.0, SP::BowAt.Z);
			const float U = Smooth01(ShivaSlideT / 0.3f);
			A->SetActorLocation(FMath::Lerp(ShivaSlideFrom, FVector(To.X, To.Y, ShivaSlideFrom.Z), U), true);
			if (ShivaSlideT >= 0.3f) ShivaSlideT = -1.f;
		}
	if (ShivaEndT >= 0.f && (ShivaEndT -= Dt) < 0.f) ToTheRoad();
	Sky.Tick(W, bChapterOn ? LS::EStage::Chapter : LS::StageAt(Shiva, SW), LS::OpenAt(Shiva, SW), Shiva, bDuskSkyBase, DuskFogBase, ShivaHidden, Dt);
	TickShivaSound(Dt, bChapterOn ? LS::FHeard() : LS::HeardAt(Shiva, SW), !bChapterOn && Sky.Stage >= LS::EStage::Court);
	ShivaBellT += Dt;
	for (int32 K = 0; K < ShivaBells.Num(); ++K)
		if (AActor* B = ShivaBells[K].Key.Get())
		{
			// (hung on two cords: the second a little behind the first and slower)
			const float T = ShivaBellT - 0.18f * K, Angle = T > 0.f && T < 6.f ? 14.f * FMath::Exp(-T / 1.5f) * FMath::Sin(T * 2.f * UE_PI / (2.3f + 0.2f * K)) : 0.f;
			B->SetActorRotation(ShivaBells[K].Value + FRotator(Angle, 0.f, 0.f));
		}
	ApplyShivaLens(Dt);
	Stick.Tick(Arin(), W->GetFirstPlayerController(), ShivaLensMode >= 3 || (ShivaLensMode == 1 && ShivaWayW > 0.5f) ? ShivaLensMode : 0);
}

void ULGMandir::TestShiva(float Dt)
{
#if !UE_BUILD_SHIPPING
	using namespace LGShivaRt;
	ALGCharacter* A = Arin();
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!A || !PC) return;
	// the devotion rule, read once a frame from the parts themselves as the last frame drew them: in the bow, and on his way
	// out to the black, no HUD, no touch buttons (they fade out in the laying's first half second; walking out he has pause),
	// no ring, no arrow, no words, and the scene's lens
	if (bShiva && Shiva.Bare())
	{
		if (Devotion.Frames == 0) Devotion.T = 0.f;
		++Devotion.Frames;
		Devotion.T += Dt;
		const ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD());
		const UUserWidget* Play = Hud ? Hud->GetWidget() : nullptr;
		const ULGTouchWidget* Touch = Hud ? Hud->GetTouch() : nullptr;
		FVector Spot;
		float Fill = 0.f;
		bool bHold = false;
		const TCHAR* Over = Play && Play->IsVisible() && Play->GetRenderOpacity() > 0.001f ? TEXT("the HUD") : Touch && Touch->IsShowingControls() && Devotion.T > 0.5f && Shiva.Holds() ? TEXT("the touch buttons")
			: Mark(Spot, Fill, bHold) ? TEXT("the ring") : WordsDrawn + 1 >= GFrameCounter ? TEXT("his words") : Mode->GetObjectiveTarget(Spot) ? TEXT("the arrow") : PC->GetViewTarget() != ShivaLens ? TEXT("the play lens") : nullptr;
		if (Over && Devotion.Bad++ == 0) Devotion.First = FString::Printf(TEXT(" (first %s, %.2f s in)"), Over, Devotion.T);
		if (ShivaLens && ShivaLensMode == 3) Devotion.LensMoved = FMath::Max(Devotion.LensMoved, FVector::Dist(ShivaLens->GetActorLocation(), Ue(SP::GateLens.At)) / 100.0);
	}
	else if (!bChapterOn && !Shiva.bBowed) Devotion = FDevotion();

	// a phone's buttons, read once a frame from the discs as the layer left them after the last one: on the forecourt and in the
	// court USE and pause alone, in every other frame all that stood before. (Where he is now and the stage of the last step: set
	// down somewhere else since then, he must have had them all back in that same frame)
	const ALGHUD* PadHud = Cast<ALGHUD>(PC->GetHUD());
	if (const ULGTouchWidget* Pad = LGTouch::IsOn() && PadHud ? PadHud->GetTouch() : nullptr; Pad && Pad->GetVisibility() == ESlateVisibility::Visible && (!bShiva || ShivaStands()))
	{
		TSet<FName> On;
		for (const ULGTouchWidget::FControl& C : Pad->GetControls())
			if (C.Fill && C.Fill->GetVisibility() != ESlateVisibility::Collapsed) On.Add(C.Action);
		const LS::FWorld Now = ShivaWorld();
		const bool bFew = bShiva && !bChapterOn && Sky.Stage >= LS::EStage::Court && (LS::InCourt(Now.X, Now.Z) || (LS::OnTheWay(Now.X, Now.Z) && SP::FOf(Now.Z) > SP::ForeOutF - 0.3));
		if (!bFew && Buttons.Few == 0) Buttons.Full = On.Difference({ FName(TEXT("Pull")), FName(TEXT("IA_Pull")) });
		const bool bRight = bFew ? On.Contains(TEXT("IA_Pause")) && On.Difference({ FName(TEXT("Pull")), FName(TEXT("IA_Pull")), FName(TEXT("IA_Pause")) }).Num() == 0 : On.Includes(Buttons.Full);
		++(bFew ? Buttons.Few : Buttons.All);
		if (!bRight && Buttons.Bad++ == 0) Buttons.First = FString::Printf(TEXT(" (first: %d stood at x %.2f f %.2f)"), On.Num(), Now.X, SP::FOf(Now.Z));
		if (bFew != Buttons.bFew)
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: the phone's buttons: %s at x %.2f f %.2f, %d on the screen (so far %d frames with USE and pause alone, %d with all %d and USE, %d wrong%s)"), bFew ? TEXT("USE and pause alone") : TEXT("all of them back"),
				Now.X, SP::FOf(Now.Z), On.Num(), Buttons.Few, Buttons.All, Buttons.Full.Num(), Buttons.Bad, *Buttons.First);
		Buttons.bFew = bFew;
	}

	const int32 Kind = CVarShivaSkyTest.GetValueOnGameThread();
	if (Kind < 1 || Kind > 3) return;
	FSkyTest& Test = SkyTest;
	if (Test.World.Get() != W) { Test = FSkyTest(); Test.World = W; }
	const FVector L = A->GetActorLocation();
	const FVector2D Here(L.Y / 100.0, SP::FOf(-L.X / 100.0));
	Test.T += Dt;
	auto Next = [&Test](int32 Part) { Test.Part = Part; Test.T = 0.f; Test.Gone = 0.0; };
	const double LaneX = 0.5 * (SP::LaneX0 + SP::LaneX1), ForeF = SP::ForecourtF0 + 1.0, WalkF = SP::FOf(SP::WalkSpot.Z);
	if (Test.Part == 0)
	{
		if (!bShiva || ShivaLensMode != 3) Test.T = 0.f;
		if (Test.T < 0.4f) return;
		if (Kind == 1) Test.Way = { Here, FVector2D(SP::AxisX, ForeF), FVector2D(LaneX, ForeF), FVector2D(LaneX, WalkF), FVector2D(7.0, WalkF) };
		else if (Kind == 3) Test.Way = { FVector2D(SP::AxisX - 0.75, SP::BowF - 0.8), FVector2D(SP::AxisX - 0.75, SP::BowF + 0.8) };   // (in the bow's reach, beside the spot the scripted walk ends at)
		else if (ShivaLevel.IsValid()) { ShivaLevel->SetShouldBeVisible(false); ShivaLevel->SetShouldBeLoaded(false); }
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: %s"), Kind == 1 ? TEXT("back out, down the lane and into the courtyard") : Kind == 3 ? TEXT("on the flags, the screen's shapes") : TEXT("the court's level unloaded under him"));
		Next(1);
		return;
	}
	if (Kind == 1)
	{
		// 9 m a second out, a second in the courtyard, and in again
		if (Test.Part == 1 && !Carry(A, Test.Way, Test.Gone += 9.0 * Dt))
		{
			Next(2);
			Algo::Reverse(Test.Way);
		}
		else if (Test.Part == 2)
		{
			Carry(A, Test.Way, 0.0);
			if (Test.T < 1.f) return;
			Test.FarSky = Sky.Stage == LS::EStage::Chapter && Sky.Gone.Num() == 0 && ShivaLensMode == 0 && PC->GetViewTarget() == A ? TEXT("the chapter's own, the play lens on him") : TEXT("NOT the chapter's own, or not the play lens");
			Next(3);
		}
		else if (Test.Part == 3 && !Carry(A, Test.Way, Test.Gone += 9.0 * Dt)) Next(4);
		else if (Test.Part == 4 && Test.T > 0.2f)
		{
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: walked back and in again: in the courtyard the sky was %s; now at x %.2f f %.2f, the sky %s"), *Test.FarSky, Here.X, Here.Y,
				Sky.Stage == LS::EStage::Gate && ShivaLensMode == 3 ? TEXT("the open court's, the gate's lens") : TEXT("NOT the open court's, or not the gate's lens"));
			Next(5);
			Test.Way = { Here, FVector2D(SP::AxisX + 2.2, SP::CourtF0 + 3.0), FVector2D(SP::AxisX + 2.2, SP::StairFootF - 1.2), FVector2D(SP::AxisX, SP::BowF - 2.0) };   // (between the way in and Nandi)
		}
		else if (Test.Part == 5)
		{
			// off the gate's view, up the court's east side to the steps and back to the way in, at a walk
			// (his view on Mahadev, as a player going round him would hold it: the scripted walk's own looks away)
			const bool bOn = Carry(A, Test.Way, Test.Gone += 3.0 * Dt);
			PC->SetControlRotation(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(SP::MurtiAt.X - Here.X, SP::MurtiF - Here.Y)), 0.0));
			int32 SX = 0, SY = 0;
			PC->GetViewportSize(SX, SY);
			FVector2D Hair;
			if (ShivaLensMode == 1 && ShivaApproachW > 0.8f && SY > 0 && PC->ProjectWorldLocationToScreen(LG::FromJs(SP::MurtiAt.X, SP::MurtiBaseY + SP::MurtiTall, SP::ZOf(SP::HairF)), Hair, true)) { Test.Sky = FMath::Min(Test.Sky, Hair.Y / SY); ++Test.Frames; }
			if (bOn) return;
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: up the court's side: %d frames on the approach's lens, %.2f of the frame open over his hair at the least; now %s"), Test.Frames, Test.Frames ? Test.Sky : 0.0, ShivaLensMode == 3 ? TEXT("the gate's lens again") : TEXT("NOT the gate's lens"));
			Next(6);
		}
		return;
	}
	if (Kind == 3)
	{
		// 1.2 s a shape; carried slowly over the flags (the scripted walk that plays this takes a man who stands still for stuck)
		static const FIntPoint Shapes[] = { { 1280, 720 }, { 1560, 720 }, { 1152, 720 }, { 960, 720 }, { 1600, 720 } };
		constexpr int32 Num = UE_ARRAY_COUNT(Shapes);
		const int32 Now = FMath::FloorToInt32(Test.T / 1.2f);
		if (Test.Part > Num + 1) return;
		if (Now >= Num) { Next(Num + 2); return; }
		Carry(A, Test.Way, 0.26 * Test.T);
		Shiva.LineT = LS::Line::At + 0.5f * LS::Line::Seconds;
		if (Test.Part != Now + 1) return;
		++Test.Part;
		if (GEngine) GEngine->Exec(W, *FString::Printf(TEXT("r.SetRes %dx%dw"), Shapes[Now].X, Shapes[Now].Y));
		int32 SX = 0, SY = 0;
		PC->GetViewportSize(SX, SY);
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: the screen asked to %dx%d (it was %dx%d)"), Shapes[Now].X, Shapes[Now].Y, SX, SY);
		return;
	}
	if (Test.Part == 1 && !bShiva)
	{
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: without the court he stands at x %.2f f %.2f, the sky %s, the lens %s"), Here.X, Here.Y, Sky.Stage == LS::EStage::Chapter && Sky.Gone.Num() == 0 ? TEXT("the chapter's own") : TEXT("NOT the chapter's own"),
			PC->GetViewTarget() == A ? TEXT("his") : TEXT("NOT his"));
		Test.Way = { Here, FVector2D(LGCore::Mandir::Plan::ExitLineX + 0.7, WalkF) };
		Next(2);
	}
	else if (Test.Part == 2)
	{
		// stood there a second and a half, then out along the walk at a walk's pace
		if (!Carry(A, Test.Way, FMath::Max(0.0, Test.T - 1.5) * 3.0) || Mode->GetStage() == ELGStage::Complete) Next(3);
	}
	else if (Test.Part == 3 && Test.T > 0.5f)
	{
		UE_LOG(LogLastGod, Log, TEXT("Shiva court: test: out along the east walk, stage %s"), Mode->GetStage() == ELGStage::Complete ? TEXT("Complete") : TEXT("NOT Complete"));
		Next(4);
	}
#endif
}

bool ULGMandir::ShivaCovers(const APlayerController* PC, FBox2D Rect) const
{
	using namespace LGShivaRt;
	const UWorld* W = GetWorld();
	if (!bShiva || !W || !PC || !PC->PlayerCameraManager) return false;
	int32 SX = 0, SY = 0;
	PC->GetViewportSize(SX, SY);
	if (SX < 2 || SY < 2) return false;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation(), Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Foot = LG::FromJs(SP::MurtiAt.X, SP::MurtiBaseY, SP::MurtiAt.Z), Face = Foot + FVector(0.0, 0.0, SP::FaceUp * SP::MurtiTall * 100.0);
	if (FVector::Dist(Foot, Cam) > 6000.0) return false;
	// (from the mandir's side: his head shows over the hall's roof from the courtyard, and from inside the hall he is behind
	// its wall. From the lane on nothing of the village stands before him)
	if (Sky.Stage == LS::EStage::Chapter)
	{
		FHitResult Hit;
		if (W->LineTraceSingleByChannel(Hit, Cam, Face, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(LGShivaCovers), false, Arin()))) return false;
	}
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Foot - Cam).GetSafeNormal2D();
	for (const SP::FSlab& S : SP::Outline)
	{
		FBox2D Box(ForceInit);
		for (int32 K = 0; K < 4; ++K)
		{
			const FVector P = Foot + Side * ((K & 1) ? S.HalfX : -S.HalfX) * 100.0 + FVector(0.0, 0.0, ((K & 2) ? S.ToY : S.FromY) * 100.0);
			FVector2D At;
			if (FVector::DotProduct(Fwd, P - Cam) < 10.0 || !PC->ProjectWorldLocationToScreen(P, At, true)) continue;
			Box += FVector2D(At.X / SX, At.Y / SY);
		}
		if (Box.bIsValid && Box.ExpandBy(0.01).Intersect(Rect)) return true;
	}
	return false;
}

void ULGMandir::TickShivaSound(float Dt, const LGCore::Shiva::FHeard& Want, bool bOurs)
{
	ULGMusicSubsystem* M = ULGMusicSubsystem::Get(Mode.Get());
	if (bOurs != bShivaHush)
	{
		// the music goes as he comes onto the forecourt, and is back once he is back down the lane; after the bow the road on has its own
		bShivaHush = bOurs;
		if (M && bOurs) M->Silence(3.f, TEXT("Mahadev's court"));
		else if (M && !bChapterOn && Mode->GetChapter() == 1) M->Explore(TEXT("mountain"), TEXT("back from Mahadev's court"));
	}
	auto Ease = [Dt](float& V, float To)
	{
		V += (To - V) * (1.f - FMath::Exp(-Dt / 0.6f));
		if (FMath::Abs(To - V) < 0.004f) V = To;
	};
	Ease(ShivaHeard.Morning, Want.Morning);
	Ease(ShivaHeard.Drone, Want.Drone);
	const ULGAudioSubsystem* S = ULGAudioSubsystem::Get(Mode.Get());
	const float Set = (S ? S->EffectsVolume : 1.f) * (M ? M->AmbienceScale() : 1.f);
	// (a loop that could not start is not asked for again until it has been let go: a build without the wave stays silent)
	auto Run = [this, Set](FShivaLoop& L, const TCHAR* Wave, const TCHAR* Bus, USceneComponent* On, float Falloff, float Volume, float Heard)
	{
		if (Heard <= 0.f)
		{
			if (UAudioComponent* C = L.At.Get()) LGAudio::StopLoop(C, 0.2f);
			L = FShivaLoop();
			return;
		}
		if (!L.bAsked)
		{
			L.bAsked = true;
			L.At = LGAudio::Loop(Mode.Get(), On, Wave, Volume * Heard, Falloff, Bus);
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: heard: %s %s"), Wave, L.At.IsValid() ? TEXT("on") : TEXT("MISSING"));
		}
		if (UAudioComponent* C = L.At.Get()) C->SetVolumeMultiplier(Volume * Heard * Set);
	};
	Run(ShivaMorning, TEXT("shiva_morning_loop"), TEXT("Ambience"), nullptr, 0.f, 1.f, ShivaHeard.Morning);
	Run(ShivaDrone, TEXT("shiva_tanpura_loop"), TEXT("Ambience"), nullptr, 0.f, 0.42f, ShivaHeard.Drone);
	AActor* Pot = ShivaLingam.Get();
	Run(ShivaDrip, TEXT("shiva_drip_loop"), TEXT("Ambience"), Pot ? Pot->GetRootComponent() : nullptr, 700.f, 0.8f, Pot && LGShivaRt::Sky.Stage >= LGCore::Shiva::EStage::Court ? ShivaHeard.Morning : 0.f);
}

void ULGMandir::SayShivaLine()
{
	Shiva.bLineDue = false;
	const float Volume = LGAudio::VoiceVolume();
	UAudioComponent* V = ShivaSound && Volume > 0.001f ? UGameplayStatics::SpawnSound2D(Mode.Get(), ShivaSound, Volume) : nullptr;
	if (V) ULGMusicSubsystem::Voice(Mode.Get(), ShivaSound);
	UE_LOG(LogLastGod, Log, TEXT("Shiva court: Arin: %s (voice %s at %.2f)"), UTF8_TO_TCHAR(LGShivaRt::LS::Line::Words), V ? TEXT("on") : ShivaSound ? TEXT("off") : TEXT("missing"), Volume);
}

void ULGMandir::DrawShivaLine(const APlayerController* PC, UCanvas* C) const
{
	using namespace LGShivaRt;
	namespace SL = LGCore::Shiva::Line;
	if (!bShiva || !Shiva.LineShows() || !C) return;
	if (ShivaLensMode != 3) return;   // (they stand by that lens: walked out again, he only says them)
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const ULGSaveSubsystem* Saves = GI ? GI->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (Saves && Saves->GetSettings() && !Saves->GetSettings()->bSubtitles) return;
	FString Said = UTF8_TO_TCHAR(SL::Words);
	const TSharedPtr<const FCompositeFont> Hindi = ULGHudWidget::HindiLine(Mode.Get(), UTF8_TO_TCHAR(SL::Voice), Said); // (in Hindi, in its own face, as every other line)
	if (ShivaCovers(PC, FBox2D(FVector2D(0.5 - SL::HalfX, Hindi ? SL::HindiInkY : SL::TopY), FVector2D(0.5 + SL::HalfX, SL::FootY)))) return;
	// the mandir's own face and colour (DrawHud's lines)
	const float Ui = C->ClipY / 720.f, T = Shiva.LineT - SL::At;
	const float Alpha = FMath::Clamp(T * 3.f, 0.f, 1.f) * FMath::Clamp((SL::Seconds - T) * 3.f, 0.f, 1.f);
	const float Size = SL::Scale * Ui * (LGTouch::IsOn() ? SL::PhoneScale : 1.f);
	FCanvasTextItem Item(FVector2D(C->ClipX * 0.5f, C->ClipY * (Hindi ? SL::HindiTopY : SL::TopY)), FText::FromString(Said), GEngine ? GEngine->GetLargeFont() : nullptr, FLinearColor(0.95f, 0.91f, 0.84f, Alpha));
	if (Hindi) Item.SlateFontInfo = FSlateFontInfo(Hindi, SL::HindiPt * Size);
	else Item.Scale = FVector2D(Size);
	Item.bCentreX = true;
	Item.bOutlined = true;
	Item.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f * Alpha);
	C->DrawItem(Item);
#if !UE_BUILD_SHIPPING
	WordsDrawn = GFrameCounter;
#endif
}

void ULGMandir::OnShivaEvent(LGCore::Shiva::EEvent E)
{
	using namespace LGShivaRt;
	if (E == LS::EEvent::RowLit)
	{
		// each row of diyas as it catches, from him down the wide court: the hall's own sound for it, softly
		LGAudio::Play(Mode.Get(), LG::FromJs(SP::AxisX, SP::FloorY + 0.2, SP::ZOf(SP::RowF[FMath::Clamp(Shiva.RowsLit, 1, SP::Rows) - 1])), { TEXT("mandir_catch") }, 0.3f, 4.f);
		return;
	}
	const char* Key = LS::EventName(E);
	UE_LOG(LogLastGod, Log, TEXT("Shiva court: %s"), UTF8_TO_TCHAR(Key));
	LGEventsRuntime::StageReached(1, UTF8_TO_TCHAR(Key));
	ALGCharacter* A = Arin();
	switch (E)
	{
	case LS::EEvent::Entered:
		ShivaBellT = 0.f;
		LGAudio::Play(Mode.Get(), LG::FromJs(SP::BellAt.X, SP::FloorY + SP::BellMouthUp, SP::BellAt.Z), { TEXT("mandir_bell") }, 0.8f, 0.f);
		break;
	case LS::EEvent::BowBegun:
		if (A)
		{
			if (UCharacterMovementComponent* Move = A->GetCharacterMovement()) Move->StopMovementImmediately();
			if (ULGComboComponent* Combo = A->GetCombo()) Combo->Interrupt();
			A->SetActorRotation(FRotator(0.f, 0.f, 0.f));
			ShivaSlideFrom = A->GetActorLocation();
			ShivaSlideT = 0.f;
		}
		break;
	case LS::EEvent::CraneBegun:
		// (the bells on their racks answer once, far off, as the light reaches him)
		LGAudio::Play(Mode.Get(), LG::FromJs(SP::AxisX - 6.3, SP::FloorY + 2.2, SP::ZOf(43.7)), { TEXT("mandir_bell") }, 0.35f, 0.f);
		break;
	case LS::EEvent::Skipped:
		break;
	case LS::EEvent::BladesTaken:
		// on his feet: whole again, his view up the court as he left it, and the lit court his to walk in
		if (A && A->GetHealth()) A->GetHealth()->ResetHealth();
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr) PC->SetControlRotation(FRotator::ZeroRotator);
		// (no music here: the drone and the morning have the lit court until the road on, whose own music the ending brings)
		break;
	case LS::EEvent::Done:
		// the road on: Chapter One's end, after a short fade to black (no hard cut from the court to the ending's shrine);
		// TickShiva begins it when the screen is dark
		if (!bChapterOn && Mode.IsValid())
		{
			if (APlayerController* EndPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
				if (EndPC->PlayerCameraManager) EndPC->PlayerCameraManager->StartCameraFade(0.f, 1.f, SP::EndFadeSeconds, FLinearColor::Black, false, true);
			ShivaEndT = SP::EndFadeSeconds + SP::EndHoldSeconds;
		}
		break;
	default:
		break;
	}
}

void ULGMandir::ApplyShivaLens(float Dt)
{
	using namespace LGShivaRt;
	ALGCharacter* A = Arin();
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!A || !PC) return;
	if (!ShivaLens)
	{
		FActorSpawnParameters SpawnP;
		SpawnP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ShivaLens = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SpawnP);
		if (ShivaLens && ShivaLens->GetCameraComponent())
		{
			ShivaLens->GetCameraComponent()->SetConstraintAspectRatio(false);
			ShivaLens->GetCameraComponent()->SetAspectRatio(16.f / 9.f);
		}
		if (!ShivaLens) return;
	}
	UCameraComponent* C = ShivaLens->GetCameraComponent();
	if (C) C->SetFieldOfView(A->GetLensFov());
	const bool bOnUs = PC->GetViewTarget() == ShivaLens;
	APlayerCameraManager* PCM = PC->PlayerCameraManager;
	const FVector Head = A->GetActorLocation() + FVector(0.0, 0.0, 60.0);
	// a lens of its own place, cut to (no blends: one idea a shot); true on the cut
	auto CutTo = [&](const LS::FLens& To, float Fov, int32 ToMode)
	{
		const FVector From = Ue(To.At), Aim = Ue(To.Aim);
		const bool bCut = !bOnUs || ShivaLensMode != ToMode || FVector::Dist(From, ShivaLens->GetActorLocation()) > 50.0;
		ShivaLens->SetActorLocationAndRotation(From, (Aim - From).Rotation());
		if (C) C->SetFieldOfView(Fov);
		if (!bOnUs) PC->SetViewTarget(ShivaLens);
		if (bCut && PCM) PCM->SetGameCameraCutThisFrame();
		ShivaLensMode = ToMode;
		HideShivaOccluders(From, Head);
		return bCut;
	};
	// shots 2 to 7
	LS::FLens L;
	float SceneFov = 0.f;
	if (Shiva.Lens(L, &SceneFov)) { CutTo(L, SceneFov, 2); return; }
	const FVector Here = A->GetActorLocation();
	const double X = Here.Y / 100.0, Z = -Here.X / 100.0;
	const bool bFree = !Shiva.bDone && !Shiva.Holds() && !A->IsCinematic() && ShivaWorld().bOpen;
	// the way's locked wides, each on its own ground: out of the Vishnu courtyard's east gate, from up the lane;
	// off the lane onto the forecourt, the far wide from the east; before the court's gate and up to the flags,
	// and after the bow out again to the black, the gate's (it frames all of Mahadev)
	const int32 Locked = Shiva.Act == LS::EAct::Leave ? 3 : !bFree ? 0 : LS::ExitLensHolds(X, Z, ShivaLensMode == 4) ? 4 : Shiva.bFore ? 5 : Shiva.bAxis ? 3 : 0;
	if (Locked)
	{
		const bool bCut = Locked == 4 ? CutTo(SP::ExitLens, SP::ExitFov, 4) : Locked == 5 ? CutTo(SP::ForeLens, SP::ForeFov, 5) : CutTo(SP::GateLens, SP::GateFov, 3);
		if (bCut && Locked != 4) { UE_LOG(LogLastGod, Log, TEXT("Shiva court: %s"), Locked == 5 ? TEXT("onto the forecourt, cut to its far wide") : Shiva.bBowed ? TEXT("on his way out, cut to the gate's lens") : TEXT("before the gate, cut to the gate's lens")); }
		ShivaApproachW = 0.f;
		ShivaWayW = 0.f;
		return;
	}
	if (ShivaLensMode >= 3)
	{
		// off a locked wide: in the lane a cut to its lens; in the court beside the gate's view a cut to the approach's as far as
		// he faces the figure (a blend begun here was cut short by that lens a frame later); in the courtyard one to the play lens
		ShivaApproachW = 0.f;
		if (bFree && LS::OnTheWay(X, Z)) { ShivaWayW = 1.f; ShivaLensMode = 1; bShivaWayCut = true; }
		else if (bFree && LS::InCourt(X, Z)) { ShivaApproachW = LS::ApproachWeight(X, Z, PC->GetControlRotation().Yaw); ShivaWayW = 0.f; ShivaLensMode = 1; bShivaWayCut = true; }
		else
		{
			// (a cut as well: the swing in from the east gate's wide went through the courtyard's wall)
			PC->SetViewTarget(A);
			if (PCM) PCM->SetGameCameraCutThisFrame();
			ShivaLensMode = 0;
			ShivaWayW = 0.f;
			HideShivaOccluders(FVector::ZeroVector, FVector::ZeroVector);
			return;
		}
	}
	if (ShivaLensMode == 2 && Shiva.Act == LS::EAct::Stay)
	{
		// (the lit court is his: from the last shot a cut to the approach's lens behind him)
		ShivaApproachW = LS::ApproachWeight(X, Z, PC->GetControlRotation().Yaw);
		ShivaWayW = 0.f;
		ShivaLensMode = 1;
		bShivaWayCut = true;
	}
	if (ShivaLensMode == 2)
	{
		// (the scene over with the chapter not gone on: never a swing out of the last wide)
		PC->SetViewTarget(A);
		if (PCM) PCM->SetGameCameraCutThisFrame();
		ShivaLensMode = 0;
		ShivaApproachW = 0.f;
		return;
	}
	// up the lane a lens over its walls behind him; in the court, off the gate's lens, the approach: the play lens lifted
	// toward the figure as he faces it, under his own hand (the stick still turns it)
	float Want = 0.f, WantWay = 0.f;
	const FVector P = A->GetActorLocation();
	// (the frame the scene lets him go in: SetCinematic comes after this)
	if (!Shiva.bDone && !Shiva.Holds() && (!A->IsCinematic() || (Shiva.Act == LS::EAct::Stay && Shiva.T <= 0.f)))
	{
		Want = LS::ApproachWeight(P.Y / 100.0, -P.X / 100.0, PC->GetControlRotation().Yaw);
		if (ShivaWorld().bOpen) WantWay = LS::WayWeight(P.Y / 100.0, -P.X / 100.0);
	}
	ShivaApproachW = FMath::FInterpTo(ShivaApproachW, Want, Dt, 3.f);
	// onto the way: a cut to its lens, not a blend from the play lens (the blend sat on the back of his head
	// against the east gate's wall for a second)
	if (WantWay >= 1.f && ShivaWayW < 0.5f && ShivaLensMode == 0) { ShivaWayW = 1.f; bShivaWayCut = true; }
	ShivaWayW = FMath::FInterpTo(ShivaWayW, WantWay, Dt, 2.f);
	if (ShivaApproachW < 0.002f && ShivaWayW < 0.002f)
	{
		if (bOnUs && ShivaLensMode == 1)
		{
			PC->SetViewTarget(A);
			if (bShivaWayCut && PCM) PCM->SetGameCameraCutThisFrame();
			bShivaWayCut = false;
			ShivaLensMode = 0;
		}
		HideShivaOccluders(FVector::ZeroVector, FVector::ZeroVector);
		return;
	}
	const UCameraComponent* Play = A->FindComponentByClass<UCameraComponent>();
	if (!Play) return;
	const double FeetY = (P.Z - (A->GetCapsuleComponent() ? A->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0)) / 100.0;
	const LS::FLens Way = LS::WayLens(P.Y / 100.0, FeetY, -P.X / 100.0);
	const FVector WayAt = Ue(Way.At), WayAim = Ue(Way.Aim);
	const FVector BaseAt = FMath::Lerp(Play->GetComponentLocation(), WayAt, static_cast<double>(ShivaWayW));
	const FQuat BaseRot = FQuat::Slerp(Play->GetComponentQuat(), (WayAim - WayAt).Rotation().Quaternion(), ShivaWayW);
	const float BaseFov = FMath::Lerp(A->GetLensFov(), SP::WayFov, ShivaWayW);
	const LS::FLens Lift = LS::ApproachLens(P.Y / 100.0, FeetY, -P.X / 100.0, PC->GetControlRotation().Yaw);
	const FVector LiftAt = Ue(Lift.At), LiftAim = Ue(Lift.Aim);
	const FVector At = FMath::Lerp(BaseAt, LiftAt, static_cast<double>(ShivaApproachW));
	const FQuat Rot = FQuat::Slerp(BaseRot, (LiftAim - LiftAt).Rotation().Quaternion(), ShivaApproachW);
	ShivaLens->SetActorLocationAndRotation(At, Rot);
	if (C) C->SetFieldOfView(FMath::Lerp(BaseFov, SP::ApproachFov, ShivaApproachW));
	if (!bOnUs) { PC->SetViewTarget(ShivaLens); }
	if (bShivaWayCut) { if (PCM) PCM->SetGameCameraCutThisFrame(); bShivaWayCut = false; }
	ShivaLensMode = 1;
	HideShivaOccluders(At, Head);
	if (ShivaWayW > 0.5f)
	{
		const LS::FPoint Cj = { At.Y / 100.0, -At.X / 100.0, At.Z / 100.0 }, Tj = { Head.Y / 100.0, -Head.X / 100.0, Head.Z / 100.0 };
		for (const TWeakObjectPtr<AActor>& N : ShivaNear)
		{
			AActor* Ac = N.Get();
			if (!Ac || ShivaNearLogged.Contains(Ac->GetFName())) continue;
			FVector O, E;
			Ac->GetActorBounds(true, O, E);
			const LS::FBox Box = { { (O.Y - E.Y) / 100.0, (-O.X - E.X) / 100.0, (O.Z - E.Z) / 100.0 }, { (O.Y + E.Y) / 100.0, (-O.X + E.X) / 100.0, (O.Z + E.Z) / 100.0 } };
			const FVector Fwd = Rot.GetForwardVector();
			const FVector Near = FBox(O - E, O + E).GetClosestPointTo(At), To = Near - At;
			const bool bBeside = To.Size() < 600.0 && (To.Size() < 1.0 || FVector::DotProduct(Fwd, To.GetSafeNormal()) > 0.5);
			if (!LS::Occludes(Box, Cj, Tj, 1.0) && !bBeside) continue;
			ShivaNearLogged.Add(Ac->GetFName());
			const UStaticMeshComponent* S = Ac->FindComponentByClass<UStaticMeshComponent>();
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: in or beside the way lens's view: %s [%s] mesh %s, %d components, centre x %.1f f %.1f, half %.1f x %.1f x %.1f m"), *Ac->GetName(), *Ac->GetClass()->GetName(),
				S && S->GetStaticMesh() ? *S->GetStaticMesh()->GetName() : TEXT("-"), Ac->GetComponents().Num(), O.Y / 100.0, SP::FOf(-O.X / 100.0), E.Y / 100.0, E.X / 100.0, E.Z / 100.0);
		}
	}
}

void ULGMandir::HideShivaOccluders(const FVector& Cam, const FVector& Target)
{
	using namespace LGShivaRt;
	// a village tree in the lens's way (or round the lens) is hidden while it is; the rest shown again. Cam == Target:
	// none hidden
	TArray<TWeakObjectPtr<AActor>> Now;
	if (!Cam.Equals(Target))
	{
		const LS::FPoint C = { Cam.Y / 100.0, -Cam.X / 100.0, Cam.Z / 100.0 }, T = { Target.Y / 100.0, -Target.X / 100.0, Target.Z / 100.0 };
		// on the way (the east gate's wide, the lane, the forecourt): every tree within 2.5 m of the lens's line to him
		// anywhere along the walk is hidden for the whole of it, from the cut onto it to the cut through the court's gate
		// (a fir's trunk beside the lane filled a fifth of the frame; hidden at a cut, never popping in view)
		if (ShivaLensMode == 1 || ShivaLensMode == 4)
			for (const TWeakObjectPtr<AActor>& Tr : ShivaWaySet) Now.AddUnique(Tr);
		for (const TWeakObjectPtr<AActor>& Tree : ShivaTrees)
		{
			AActor* Tr = Tree.Get();
			if (!Tr) continue;
			FVector O, E;
			Tr->GetActorBounds(true, O, E);
			const FVector Lo = O - E, Hi = O + E;
			// JS metres: x = UE Y, z = -UE X, y = UE Z; the tree's whole box
			const double Cx = O.Y / 100.0, Cz = -O.X / 100.0, Hx = E.Y / 100.0, Hz = E.X / 100.0;
			const LS::FBox Box = { { Cx - Hx, Cz - Hz, Lo.Z / 100.0 }, { Cx + Hx, Cz + Hz, Hi.Z / 100.0 } };
			if (LS::Occludes(Box, C, T, 2.0)) Now.Add(Tree);   // (2 m about it: b10 to b12 had a fir's trunk filling a quarter of the lane's frame beside him)
		}
	}
	for (const TWeakObjectPtr<AActor>& Was : ShivaHidden)
		if (AActor* Ac = Was.Get()) if (!Now.Contains(Was) && !Sky.Hides(Ac)) Ac->SetActorHiddenInGame(false);
	for (const TWeakObjectPtr<AActor>& Is : Now)
		if (AActor* Ac = Is.Get()) if (!ShivaHidden.Contains(Is))
		{
			Ac->SetActorHiddenInGame(true);
			const UStaticMeshComponent* HS = Ac->FindComponentByClass<UStaticMeshComponent>();
			UE_LOG(LogLastGod, Log, TEXT("Shiva court: %s (%s) hidden from the lens (in its way)"), *Ac->GetName(), HS && HS->GetStaticMesh() ? *HS->GetStaticMesh()->GetName() : TEXT("?"));
		}
	ShivaHidden = MoveTemp(Now);
}

void ULGMandir::FitShivaMurti()
{
	using namespace LGShivaRt;
	AActor* M = ShivaMurti.Get();
	UStaticMeshComponent* SMC = M ? M->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!SMC) return;
	const FString Path = CVarShivaMurtiMesh.GetValueOnGameThread();
	UStaticMesh* Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path)).LoadSynchronous();
	if (!Mesh) { UE_LOG(LogLastGod, Warning, TEXT("Shiva court: lg.ShivaMurtiMesh %s did not load: the level's own figure kept"), *Path); return; }
	// its height fitted to the plan, its lotus on the plinth's top, on the court's axis where the level has it: a figure
	// made again under the same name since the level was built, and another one named here. One that fits stands as it is
	const bool bOwn = Mesh == SMC->GetStaticMesh();
	const FBox B = Mesh->GetBoundingBox();
	const double K = SP::MurtiTall * 100.0 / FMath::Max(1.0, B.Max.Z - B.Min.Z);
	const FVector Was = M->GetActorLocation(), At(Was.X, Was.Y, SP::MurtiBaseY * 100.0 - B.Min.Z * K);
	if (bOwn && M->GetActorScale3D().Equals(FVector(K), 1e-3 * K) && At.Equals(Was, 0.5)) { UE_LOG(LogLastGod, Log, TEXT("Shiva court: the figure is %s, %.1f m"), *Mesh->GetName(), SP::MurtiTall); return; }
	SMC->SetMobility(EComponentMobility::Movable);
	if (!bOwn) SMC->SetStaticMesh(Mesh);
	M->SetActorScale3D(FVector(K));
	M->SetActorLocation(At);
	UE_LOG(LogLastGod, Log, TEXT("Shiva court: the figure %s %s, fitted (x%.3f to %.1f m)"), bOwn ? TEXT("is") : TEXT("swapped for"), *Mesh->GetName(), K, SP::MurtiTall);
}
