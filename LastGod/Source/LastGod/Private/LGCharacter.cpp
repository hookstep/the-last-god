// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGCharacter.h"
#include "LGLaterOpen.h"
#include "LGSolid.h"
#include "LGPeopleStopRuntime.h"
#include "LGCore/LGStride.h"
#include "LGCore/LGForge.h"
#include "LGCore/LGDifficulty.h"
#include "LGFaceComponent.h"
#include "Misc/Paths.h"
#include "LGCore/LGPhone.h"
#include "LGTouch.h"
#include "UObject/UObjectIterator.h"
#include "Components/LocalLightComponent.h"
#include "Animation/AnimMontage.h"
#include "LGMotion.h"
#include "LGSave.h"
#include "LGPuzzle.h"
#include "LGSurgeFX.h"
#include "LastGod.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCameraGuard.h"
#include "LGCameraRig.h"
#include "LGComboComponent.h"
#include "LGData.h"
#include "LGEnemy.h"
#include "LGFX.h"
#include "LGCore/LGPoise.h"
#include "LGTetherComponent.h"
#include "LGChapter.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGHUD.h"
#include "LGAnim.h"
#include "LGAnimInstance.h"
#include "LGLookSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "LGAudio.h"
#include "LGArmQA.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "LGCore/LGAudioPick.h"
#include "LGTetherComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "LGCore/LGPit.h"
#include "LGCore/LGFall.h"
#include "LGPlayBounds.h"
#include "LGTutorial.h"
#include "LGCore/LGMardunFight.h"
#include "LGHelpRuntime.h"
#include "LGPitScan.h"

namespace
{
	// the air, the guard, the side step, the Ash Roll
	constexpr float GravityRise = 24.f, GravityFall = 32.f, Terminal = 22.f, JumpSpeed = 8.76f, HoldGravity = 0.55f, HoldTime = 0.26f, HoldFrom = 0.06f;
	constexpr float TakeoffTime = 0.05f, DoubleSpeed = 7.59f, DoubleAfter = 0.1f, Coyote = 0.12f, JumpBuffer = 0.15f;
	constexpr float GlideFall = 2.2f, GlideDrain = 20.f, GlideMinStamina = 5.f, GlideEase = 6.f, GlideAfter = 0.25f;
	constexpr float HardLanding = 4.f, SoftLandTime = 0.08f, HardLandTime = 0.32f, HardLandRollAfter = 0.12f, AirMoveGravity = 0.3f;
	constexpr float DodgeDuration = 0.8f, DodgeDistance = 330.f, DodgeInvincible = 0.46f, DodgeCost = 23.f;
	constexpr float SideDuration = 0.26f, SideDistance = 220.f, SideImmuneTo = 0.16f, SideCost = 10.f, SideAttackAfter = 0.18f;
	constexpr float GuardArcDeg = 60.2f /* 1.05 rad */, GuardChip = 0.15f, GuardCost = 12.f, GuardHeavyCost = 22.f, GuardSlide = 0.6f;
	constexpr float GuardBreakStagger = 0.8f, ParryWindow = 0.2f, ParryLockout = 0.4f, ParryStagger = 1.3f, GuardSpeed = 160.f;
	constexpr float FuryTaken = 0.7f, FuryGainTaken = 0.5f, FuryParry = 15.f, FuryPerfect = 8.f;
	const float EngineGravity = 9.8f; // UE's default gravity, m/s^2: GravityScale = wanted / EngineGravity (not G: a unity build put it beside LGEnemy's ground hit)

	struct FLGKeyBind { FKey Key; bool bNegateX = false, bNegateY = false, bSwizzle = false; };
	struct FButtonBind { const TCHAR* Name; TArray<FKey> Keys; };
}

ALGCharacter::ALGCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(38.f, 96.f); // Arin is 1.95 m tall

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, FMath::RadiansToDegrees(14.f), 0.f); // 14 radians a second
	Move->MaxWalkSpeed = 590.f;   // jog 5.9 m/s (sprint 7.4, walk 1.6)
	Move->MaxAcceleration = 3000.f;
	Move->BrakingDecelerationWalking = 3600.f;
	Move->GroundFriction = 8.f;
	Move->JumpZVelocity = JumpSpeed * 100.f;
	Move->AirControl = 14.f / 30.f; // 14 m/s^2 of the 30 m/s^2 ground acceleration
	Move->FallingLateralFriction = 0.f;
	Move->GravityScale = GravityRise / EngineGravity;
	Move->MaxStepHeight = 35.f;     // he steps up and down 0.35 m
	Move->SetWalkableFloorAngle(50.f);
	// smaller movement steps when a frame runs long (a phone's hitch: a 0.3 s frame was 6 steps of 0.05, now
	// 12 of 0.025), so a sweep never starts a step already inside the ground
	Move->MaxSimulationTimeStep = 0.025f;
	Move->MaxSimulationIterations = 12;

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->bUsePawnControlRotation = true;
	SpringArm->TargetArmLength = 275.f;
	SpringArm->ProbeSize = 20.f;
	// (the lens went through a cabin roof): the arm also stops at whatever blocks sight
	SpringArm->bDoCollisionTest = true;
	SpringArm->ProbeChannel = ECC_Visibility;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 15.f;
	// (on the iPhone and the Mac: the Raincaller Captain's chapter failed the Drumback gate on two hidden-
	// head frames, the first frame of play after the yard was given back): a beat that places him 200 m away left the lag's
	// target in the yard, the arm's probe ran from him toward it and stopped 35 cm out. At a run the lag is under 0.4 m, so a
	// 3 m bound never touches play; after a placement the lens is at most 3 m behind its place
	SpringArm->CameraLagMaxDistance = 300.f;
	SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 46.f));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->SetFieldOfView(52.f);
	// loop 7: 0.35 smeared every key pose of the strip, so 0.1 here. v0.5 loop 24: no override at all: the camera's
	// settings win over the level's volume, so this 0.1 kept motion blur on under every look's MotionBlurAmount 0.0 and
	// smeared the fight frames on each camera kick and lock turn ("motion-blurred smears", loops 2-22)
	Camera->PostProcessSettings.bOverride_MotionBlurAmount = false;

	CameraRig = CreateDefaultSubobject<ULGCameraRig>(TEXT("CameraRig"));
	Combo = CreateDefaultSubobject<ULGComboComponent>(TEXT("Combo"));
	Tethers = CreateDefaultSubobject<ULGTetherComponent>(TEXT("Tethers"));
	Health = CreateDefaultSubobject<ULGHealthComponent>(TEXT("Health"));

	// the father's sword (before the awakening): a placeholder blade in the right hand
	FatherSword = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FatherSword"));
	FatherSword->SetupAttachment(GetMesh(), TEXT("hand_r"));
	FatherSword->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Blade(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Blade.Succeeded()) FatherSword->SetStaticMesh(Blade.Object);
	FatherSword->SetRelativeLocation(FVector(0.f, 55.f, 0.f));
	FatherSword->SetRelativeScale3D(FVector(0.04f, 1.1f, 0.08f));
	// his sword, modelled along +X from the grip like the raiders' axe, so a quarter turn lays it along the hand's +Y
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sword(TEXT("/Game/Weapons/SM_FatherSword.SM_FatherSword"));
	if (Sword.Succeeded())
	{
		FatherSword->SetStaticMesh(Sword.Object);
		FatherSword->SetRelativeLocation(FVector::ZeroVector);
		FatherSword->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		FatherSword->SetRelativeScale3D(FVector(1.f));
	}

	// the placeholder body: the UE5 mannequin (Scripts/import_assets.py copies it from the engine's templates)
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (Body.Succeeded())
	{
		GetMesh()->SetSkeletalMeshAsset(Body.Object);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -96.f), FRotator(0.f, -90.f, 0.f));
	}
	// scorch decals and the like belong to the ground, not to Arin; a moving body kept the global distance field
	// rebuilding every frame (~1.2 ms on the M5), and Lumen does not need it
	GetMesh()->SetReceivesDecals(false);
	GetMesh()->bAffectDistanceFieldLighting = false;
	static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(TEXT("/Game/Characters/Mannequins/Anims/ABP_LastGodArin"));
	if (Anim.Succeeded()) GetMesh()->SetAnimInstanceClass(Anim.Class);
	// the motion matching driver the body retargets its locomotion from (LGMotion.h)
	BodyDriver = LGMotion::CreateDriver(this);
}

void ALGCharacter::BeginPlay()
{
	Super::BeginPlay();
	LGMotion::SetupDriver(this);
	// Arin's own body (Scripts/import_characters.py) on the mannequin skeleton, scaled to his 1.95 m; the
	// mannequin stays as the fallback
	if (LG::ApplyCharacter(GetMesh(), TEXT("Arin")))
	{
		GetMesh()->SetRelativeScale3D(FVector(1.12f, 1.12f, 1.07f));
		// the v7 head (lg.ArinHead 7) or the v6 face (6); when its assets are missing or the switch is 0, as before
		const int32 Head = LG::ArinHead();
		// (the v7 head with the long beard, lg.ArinBeard 1, is a second head, ArinV7L; without it the short-beard one)
		bV7Head = Head == 7 && ((LG::ArinBeard() == 1 && LG::AttachMetaFace(GetMesh(), TEXT("ArinV7L"), true)) || LG::AttachMetaFace(GetMesh(), TEXT("ArinV7"), true));
		if (!(bV7Head || (Head == 6 && LG::AttachMetaFace(GetMesh(), TEXT("ArinV6"), true))))
			LG::AttachMetaFace(GetMesh(), TEXT("Arin"));
		// the painted outfit and the rebuilt mantle (lg.ArinOutfit 1), on the long-beard v7 head only
		if (bV7Head) ApplyOutfit();
		// (a chapter's own look is applied before he begins play: the level's light is read from it here)
		if (bV7Head)
		{
			const ULGLookSubsystem* Look = GetWorld() ? GetWorld()->GetSubsystem<ULGLookSubsystem>() : nullptr;
			SetSkinLevelLight(Look ? Look->GetArinLevelLight() : SkinLevelLight);
		}
	}
	// his face lives (blinks, scowls, roars, grieves; LGFaceComponent.h)
	ULGFaceComponent::Attach(this);
	ULGPeopleStop::Install(this); // he stops at people
	CameraRig->Setup(SpringArm, Camera, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	// falling snow and drifting ash in a box that rides with the lens (world-space particles, so they do not swim)
	// a cold rim on the fighters (loops 16-32: "dark figures, no rim light to separate them"): a shadowless directional
	// light riding the camera and shining back at it from beyond the subject, lighting only channel 1 (Arin and the foes)
	if (UDirectionalLightComponent* Rim = NewObject<UDirectionalLightComponent>(this, TEXT("RimLight")))
	{
		Rim->SetupAttachment(Camera);
		Rim->SetRelativeRotation(FRotator(-28.f, 180.f, 0.f));
		// loop 9: 4 -> 6 (loop 8: "near-black silhouettes, weak fill"); v0.4 loop 43: 10, and the frontal fill down to
		// 1.1 (loops 41-42: "the hero and foes sit in flat low-contrast ambient light with no rim")
		Rim->SetIntensity(10.0f);
		Rim->SetLightColor(FLinearColor(0.72f, 0.82f, 1.f));
		Rim->SetCastShadows(false);
		// (the film team: white specks on the raiders' and the guards' helmets): it comes from beyond them at a grazing
		// angle, so its gleam on worn iron was near white and broke up on the iron's fine normals, spot by spot. A third of the
		// gleam; its light on cloth, fur and skin is as it was
		Rim->SetSpecularScale(0.3f);
		Rim->bAtmosphereSunLight = false;
		// never the forward-shading / fog light (it competed with the sun: an on-screen warning in every build)
		Rim->ForwardShadingPriority = -100;
		Rim->LightingChannels.bChannel0 = false;
		Rim->LightingChannels.bChannel1 = true;
		Rim->RegisterComponent();
	}
	// loop 21: a soft frontal fill from the lens on the same channel (loop 20: "the characters crush to near-black
	// silhouettes" against the snow)
	if (UDirectionalLightComponent* Fill = NewObject<UDirectionalLightComponent>(this, TEXT("FillLight")))
	{
		Fill->SetupAttachment(Camera);
		Fill->SetRelativeRotation(FRotator(-12.f, 0.f, 0.f));
		Fill->SetIntensity(1.1f);
		Fill->SetLightColor(FLinearColor(1.f, 0.93f, 0.85f));
		Fill->SetCastShadows(false);
		Fill->bAtmosphereSunLight = false;
		Fill->ForwardShadingPriority = -100;
		Fill->LightingChannels.bChannel0 = false;
		Fill->LightingChannels.bChannel1 = true;
		Fill->RegisterComponent();
	}
	// a 3/4 key from the lens's left and above on the same channel (the audit: "characters merge into dark
	// backgrounds", v0.5 11/12 "Arin a black silhouette"); the looks set all three per area (Look*.json "CharLights")
	if (UDirectionalLightComponent* Key = NewObject<UDirectionalLightComponent>(this, TEXT("KeyLight")))
	{
		Key->SetupAttachment(Camera);
		Key->SetRelativeRotation(FRotator(-35.f, -40.f, 0.f));
		Key->SetIntensity(0.f);
		Key->SetLightColor(FLinearColor(1.f, 0.9f, 0.78f));
		Key->SetCastShadows(false);
		Key->bAtmosphereSunLight = false;
		Key->ForwardShadingPriority = -100;
		Key->LightingChannels.bChannel0 = false;
		Key->LightingChannels.bChannel1 = true;
		Key->RegisterComponent();
	}
	if (UPointLightComponent* P = NewObject<UPointLightComponent>(this, TEXT("ArinRim")))
	{
		P->SetupAttachment(GetRootComponent());
		P->SetUsingAbsoluteLocation(true);
		P->SetIntensityUnits(ELightUnits::Candelas);
		P->SetIntensity(90.f);
		P->SetAttenuationRadius(420.f);
		P->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));
		P->SetCastShadows(false);
		P->LightingChannels.bChannel0 = false;
		P->LightingChannels.bChannel1 = true;
		P->SetVisibility(false);
		P->RegisterComponent();
		ArinRim = P;
	}
	if (UPointLightComponent* P = NewObject<UPointLightComponent>(this, TEXT("PitFill")))
	{
		P->SetupAttachment(GetRootComponent());
		P->SetRelativeLocation(FVector(0.f, 0.f, 260.f));
		P->SetIntensityUnits(ELightUnits::Candelas);
		P->SetIntensity(0.f);
		P->SetAttenuationRadius(900.f);
		P->SetLightColor(FLinearColor(1.f, 0.86f, 0.68f));
		P->SetCastShadows(false);
		P->SetVisibility(false);
		P->RegisterComponent();
		PitFill = P;
	}
	GetMesh()->LightingChannels.bChannel1 = true;
	GetMesh()->MarkRenderStateDirty();
	// his ready stance stands straighter (the capture leans forward, head bowed)
	if (ULGAnimInstance* Body = Cast<ULGAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		Body->Upright = 22.f;
		// his head steadied while he runs (it "keeps moving or shaking"): three fifths of the way to a
		// slowly following copy of itself, the body below untouched (LGAnimInstance.h)
		Body->HeadSteady = 0.6f;
		// his arms a little longer; -devArmScale= for QA
		float Arms = ArmLength;
		FParse::Value(LGLaunch::Line(), TEXT("devArmScale="), Arms);
		Body->ArmScale = FMath::Clamp(Arms, 0.9f, 1.15f);
	}
	if (UNiagaraSystem* Snow = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/VFX/NS_SnowFall.NS_SnowFall")))
		UNiagaraFunctionLibrary::SpawnSystemAttached(Snow, Camera, NAME_None, FVector(600.f, 0.f, 300.f), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false);
	Combo->SetWeapon(LGCore::EWeapon::Tethers); // the chains only (no sword moves)
	UpdateWeaponVisuals();
	if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(-6.f, GetActorRotation().Yaw, 0.f));
}

// ---------------- input ----------------
UInputAction* ALGCharacter::MakeAction(FName Name, bool bAxis2D)
{
	// (a rebind builds the mapping again over the same actions)
	if (TObjectPtr<UInputAction>* Have = Actions.Find(Name)) return *Have;
	UInputAction* IA = NewObject<UInputAction>(this, Name);
	IA->ValueType = bAxis2D ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
	Actions.Add(Name, IA);
	return IA;
}

// The v0.10 keys and a gamepad layout (Content/Data/InputMapping.md).
void ALGCharacter::BuildInput()
{
	BuiltMapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Arin_Code"));
	auto Map = [this](UInputAction* IA, const FLGKeyBind& B)
	{
		FEnhancedActionKeyMapping& M = BuiltMapping->MapKey(IA, B.Key);
		// a controller's sticks seldom rest at exactly nothing, and any push at all is a whole walk (LGStride.h): under
		// StickRest of the throw a stick is at rest. (Here and not in OnMove: a stick at rest then moves nothing at all, and
		// does not write over the thumb on the glass.)
		if (B.Key == EKeys::Gamepad_Left2D || B.Key == EKeys::Gamepad_Right2D)
		{
			UInputModifierDeadZone* Z = NewObject<UInputModifierDeadZone>(BuiltMapping);
			Z->LowerThreshold = LGCore::Stride::StickRest;
			Z->Type = EDeadZoneType::Radial;
			M.Modifiers.Add(Z);
		}
		if (B.bSwizzle)
		{
			UInputModifierSwizzleAxis* S = NewObject<UInputModifierSwizzleAxis>(BuiltMapping);
			S->Order = EInputAxisSwizzle::YXZ;
			M.Modifiers.Add(S);
		}
		if (B.bNegateX || B.bNegateY)
		{
			UInputModifierNegate* N = NewObject<UInputModifierNegate>(BuiltMapping);
			N->bX = B.bNegateX;
			N->bY = B.bNegateY;
			N->bZ = false;
			M.Modifiers.Add(N);
		}
	};
	UInputAction* Move = MakeAction(TEXT("IA_Move"), true);
	Map(Move, { EKeys::W, false, false, true });
	Map(Move, { EKeys::S, true, false, true });
	Map(Move, { EKeys::A, true, false, false });
	Map(Move, { EKeys::D, false, false, false });
	// arrow keys move too
	Map(Move, { EKeys::Up, false, false, true });
	Map(Move, { EKeys::Down, true, false, true });
	Map(Move, { EKeys::Left, true, false, false });
	Map(Move, { EKeys::Right, false, false, false });
	Map(Move, { EKeys::Gamepad_Left2D });
	UInputAction* Look = MakeAction(TEXT("IA_Look"), true);
	Map(Look, { EKeys::Mouse2D, false, true });
	Map(Look, { EKeys::Gamepad_Right2D, false, true });

	const FButtonBind Buttons[] = {
		{ TEXT("IA_Light"), { EKeys::J, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Left } },
		{ TEXT("IA_Heavy"), { EKeys::K, EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Top } },
		{ TEXT("IA_Jump"), { EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom } },
		{ TEXT("IA_Roll"), { EKeys::L, EKeys::Gamepad_FaceButton_Right } },
		{ TEXT("IA_Shift"), { EKeys::LeftShift } },
		{ TEXT("IA_Sprint"), { EKeys::Gamepad_LeftThumbstick } },
		{ TEXT("IA_Walk"), { EKeys::C } },
		{ TEXT("IA_Guard"), { EKeys::Q, EKeys::Gamepad_LeftTriggerAxis } },
		{ TEXT("IA_Fury"), { EKeys::R, EKeys::Gamepad_DPad_Up } },
		{ TEXT("IA_Pull"), { EKeys::E, EKeys::Gamepad_RightTriggerAxis } },
		{ TEXT("IA_Surge"), { EKeys::F, EKeys::Gamepad_RightShoulder } },
		{ TEXT("IA_Lock"), { EKeys::Tab, EKeys::MiddleMouseButton, EKeys::Gamepad_RightThumbstick } },
		{ TEXT("IA_Swap"), { EKeys::X, EKeys::Gamepad_DPad_Left } },
		{ TEXT("IA_Sidestep"), { EKeys::Gamepad_LeftShoulder } },
		{ TEXT("IA_Pause"), { EKeys::Escape, EKeys::Gamepad_Special_Right } },
		{ TEXT("IA_Back"), { EKeys::Android_Back } }, // Android's back button and back gesture (GoBack)
		// 1.0.39: free look (the phone's EYE button) while held
		{ TEXT("IA_FreeLook"), { EKeys::LeftAlt, EKeys::Gamepad_DPad_Down } },
		// double-tap detection for the Flicker Step (the keys also drive IA_Move)
		{ TEXT("IA_TapF"), { EKeys::W, EKeys::Up } }, { TEXT("IA_TapB"), { EKeys::S, EKeys::Down } }, { TEXT("IA_TapL"), { EKeys::A, EKeys::Left } }, { TEXT("IA_TapR"), { EKeys::D, EKeys::Right } },
	};
	// the player's keyboard rebinds (Settings > Key Bindings) replace an action's first keyboard key
	const ULGSettingsSave* Set = GetGameInstance() && GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()->GetSettings() : nullptr;
	for (const FButtonBind& B : Buttons)
	{
		UInputAction* IA = MakeAction(B.Name, false);
		// the move list opens while paused too
		if (FCString::Strcmp(B.Name, TEXT("IA_Pause")) == 0 || FCString::Strcmp(B.Name, TEXT("IA_Back")) == 0) IA->bTriggerWhenPaused = true;
		const FKey* Over = Set ? Set->Keys.Find(FName(B.Name)) : nullptr;
		bool bReplaced = false;
		for (const FKey& K : B.Keys)
		{
			const bool bKeyboard = !K.IsGamepadKey() && !K.IsMouseButton();
			if (Over && bKeyboard && !bReplaced) { Map(IA, { *Over }); bReplaced = true; }
			else Map(IA, { K });
		}
	}
}

void ALGCharacter::RebindKeys()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	UEnhancedInputLocalPlayerSubsystem* Sub = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!Sub || MappingContext) return;
	if (BuiltMapping) Sub->RemoveMappingContext(BuiltMapping);
	BuildInput();
	Sub->AddMappingContext(BuiltMapping, 0);
}

void ALGCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UInputMappingContext* Mapping = MappingContext;
	if (!Mapping)
	{
		BuildInput();
		Mapping = BuiltMapping;
	}
	else
	{
		for (const FEnhancedActionKeyMapping& M : Mapping->GetMappings())
			if (M.Action) Actions.Add(M.Action->GetFName(), const_cast<UInputAction*>(M.Action.Get()));
	}
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			Sub->AddMappingContext(Mapping, 0);

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		UE_LOG(LogLastGod, Error, TEXT("Arin needs the Enhanced Input component (Config/DefaultInput.ini)"));
		return;
	}
	for (const TPair<FName, TObjectPtr<UInputAction>>& It : Actions)
	{
		if (It.Key == TEXT("IA_Move"))
		{
			EIC->BindAction(It.Value, ETriggerEvent::Triggered, this, &ALGCharacter::OnMove);
			EIC->BindAction(It.Value, ETriggerEvent::Completed, this, &ALGCharacter::OnMoveDone);
		}
		else if (It.Key == TEXT("IA_Look")) EIC->BindAction(It.Value, ETriggerEvent::Triggered, this, &ALGCharacter::OnLook);
		else
		{
			EIC->BindAction(It.Value, ETriggerEvent::Started, this, &ALGCharacter::OnActionStarted);
			EIC->BindAction(It.Value, ETriggerEvent::Completed, this, &ALGCharacter::OnActionCompleted);
		}
	}
}

void ALGCharacter::OnMove(const FInputActionValue& V)
{
	if (bMenuOpen) return;
	MoveInput = V.Get<FVector2D>();
	bBotMove = false;
}

void ALGCharacter::OnLook(const FInputActionValue& V)
{
	if (bLookHeld) return; // a scene holds the view (SetLookHeld)
	const FVector2D L = V.Get<FVector2D>();
	AddControllerYawInput(L.X);
	AddControllerPitchInput(L.Y);
	MarkManualLook(L);
}

void ALGCharacter::OnActionStarted(const FInputActionInstance& Instance)
{
	if (const UInputAction* IA = Instance.GetSourceAction()) OnAction(IA->GetFName(), true);
}

void ALGCharacter::OnActionCompleted(const FInputActionInstance& Instance)
{
	if (const UInputAction* IA = Instance.GetSourceAction()) OnAction(IA->GetFName(), false);
}

void ALGCharacter::BotPress(FName Action) { OnAction(Action, true); }
void ALGCharacter::BotRelease(FName Action) { OnAction(Action, false); }

FString ALGCharacter::HeldButtons() const
{
	TArray<FString> Held;
	if (bGuardHeld) Held.Add(TEXT("guard"));
	if (bSprintHeld) Held.Add(TEXT("sprint"));
	if (bJumpHeld) Held.Add(TEXT("jump"));
	if (bWalkHeld) Held.Add(TEXT("walk"));
	if (bShiftDown) Held.Add(TEXT("shift"));
	return FString::Join(Held, TEXT(" "));
}

void ALGCharacter::SetCinematic(bool bOn)
{
	bCinematic = bOn;
	if (bOn) SkipHeld.Begin(); else SkipHeld.End();
	if (bOn)
	{
		MoveInput = FVector2D::ZeroVector;
		bGuard = false;
		Combo->Interrupt();
		LGAnim::Stop(this, TEXT("ready"), 0.4f); // he stands calm through a scene
	}
}

void ALGCharacter::LetGoHeld(const FString& A)
{
	if (A == TEXT("IA_Light")) Combo->ReleaseLight();
	else if (A == TEXT("IA_Heavy")) Combo->ReleaseHeavy();
	else if (A == TEXT("IA_Jump")) bJumpHeld = false;
	else if (A == TEXT("IA_Shift")) bShiftDown = false; // (no roll: a scene is playing)
	else if (A == TEXT("IA_Sprint")) bSprintHeld = false;
	else if (A == TEXT("IA_Walk")) bWalkHeld = false;
	else if (A == TEXT("IA_Guard")) Guard(false);
}

// the buttons that skip a scene when held, each with an id of its own (0: not one of them)
static int32 SkipKeyOf(const FString& A)
{
	static const TCHAR* const SkipKeys[] = { TEXT("IA_Jump"), TEXT("IA_Light"), TEXT("IA_Pull"), TEXT("IA_Use"), TEXT("IA_Tether") };
	for (int32 I = 0; I < UE_ARRAY_COUNT(SkipKeys); ++I) if (A == SkipKeys[I]) return I + 1;
	return 0;
}

// In play it is the pause button's press, but not one that the playing thumb made at the screen's edge; in the layout
// editor it is DONE; under a loading card it waits (the menu's pages take it themselves)
void ALGCharacter::GoBack()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (!Hud || Hud->IsLoadingGateUp()) return;
	ULGTouchWidget* Touch = Hud->GetTouch();
	if (Touch && Touch->IsEditing()) { Touch->FinishEdit(); return; }
	if (Touch && !Touch->BackTakes()) { UE_LOG(LogLastGod, Log, TEXT("Back: a finger plays, no page opens")); return; }
	OnAction(TEXT("IA_Pause"), true);
	OnAction(TEXT("IA_Pause"), false);
}

void ALGCharacter::OnAction(FName Action, bool bPressed)
{
	// (a fall death takes the controls: no jump, glide or blow saves him once it is decided)
	if (bPressed && IsFallDying()) return;
	if (Action == TEXT("IA_Back")) { if (bPressed) GoBack(); return; }
	const FString A = Action.ToString();
	const double Now = GetWorld()->GetTimeSeconds();
	if (bPressed) { ActionPressedAt.Add(Action, FPlatformTime::Seconds()); ActionsHeld.Add(Action); }
	else ActionsHeld.Remove(Action);
	// EYE: free look while held (a release always lets go, a press in a scene or a menu does nothing)
	if (A == TEXT("IA_FreeLook"))
	{
		if (bPressed) BeginFreeLook();
		else EndFreeLook();
		return;
	}
	// in an automated run (bench, bots, chaos) the pause button does nothing: a press on the device during a bench
	// toggled the bare move list over the scene (the touch bot is not automated and still opens the pause menu)
	if (A == TEXT("IA_Pause"))
		if (const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->IsAutomated()) return;
	// the Warden's finisher takes the face buttons while its prompts are up: ATTACK (or HEAVY) is the tap and the
	// hold, DODGE the swipe; the rest wait (pause still pauses)
	if (ALGEnemy* Fin = FinisherFoe.Get(); Fin && Fin->InFinisher() && A != TEXT("IA_Pause"))
	{
		if (A == TEXT("IA_Light") || A == TEXT("IA_Heavy") || A == TEXT("IA_Use") || A == TEXT("IA_Tether") || A == TEXT("IA_Pull")) { if (bPressed) Fin->FinisherPress(); else Fin->FinisherRelease(); }
		else if (bPressed && (A == TEXT("IA_Roll") || A == TEXT("IA_Shift") || A == TEXT("IA_Jump") || A == TEXT("IA_Sidestep"))) Fin->FinisherSwipe();
		// a button let go during the finisher is let go, as in a scene: swallowed here, a charge or a guard held when
		// he caught the haft stayed held after it with no finger down, until that button was pressed and let go again
		if (!bPressed) LetGoHeld(A);
		return;
	}
	// pause and the menus come first; in a cutscene the face buttons only skip it
	if (bPressed && A == TEXT("IA_Pause") && !bMenuOpen)
		if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->OnPausePressed()) return;
	// The drake exchange consumes the recorded attack/context edges itself. Locomotion,
	// dodge and pause keep their normal handlers; a carried tap must not skip a scene.
	if (!bMenuOpen)
		if (ALGDrakeFight* Drake = ALGDrakeFight::Get(GetWorld()); Drake && Drake->Rules().Exchange.Active())
			if (A == TEXT("IA_Light") || A == TEXT("IA_Heavy") || A == TEXT("IA_Pull") || A == TEXT("IA_Use") || A == TEXT("IA_Tether") || A == TEXT("IA_Swap"))
			{
				if (!bPressed) LetGoHeld(A);
				return;
			}
	// the mandir's and the sthan's bow (LGMandirRuntime.h): E or USE held on the bow's spot, its press and its release
	if (!bCinematic && !bMenuOpen && (A == TEXT("IA_Pull") || A == TEXT("IA_Use") || A == TEXT("IA_Tether")))
		if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->BowHoldTakes(bPressed))
		{
			if (!bPressed) LetGoHeld(A);
			return;
		}
	if (bCinematic)
	{
		// the darshan's film is skipped by holding (LGCore::Darshan::HoldToSkip), so a skip button's press and its
		// release both go to it (the phone's skip corner sends JUMP down and up)
		if (A == TEXT("IA_Pull") || A == TEXT("IA_Use") || A == TEXT("IA_Tether") || A == TEXT("IA_Jump") || A == TEXT("IA_Light"))
			if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->DarshanHolds())
			{
				Mode->DarshanHold(bPressed);
				if (!bPressed) LetGoHeld(A);
				return;
			}
		// every other scene is held through too (TickSkipHold); one press skipped it at once, under a thumb still
		// hammering ATTACK
		if (const int32 Key = SkipKeyOf(A)) { if (bPressed) SkipHeld.Down(Key); else SkipHeld.Up(Key); }
		// a button let go during a scene is let go (the phone layer lifts every finger as a scene starts, and a
		// swing from a tether post is a scene too): swallowed here, the guard, the run and the glide stayed held after it
		// with no finger down, until that button was pressed and let go again
		if (!bPressed) LetGoHeld(A);
		return;
	}
	if (bMenuOpen)
	{
		// the burned stone's menu: W / S pick, L / Space buy, E / Esc / roll close
		if (!bPressed) return;
		const APlayerController* PC = Cast<APlayerController>(GetController());
		ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		if (!Hud) { bMenuOpen = false; return; }
		if (A == TEXT("IA_TapF")) Hud->MenuStep(-1);
		else if (A == TEXT("IA_TapB")) Hud->MenuStep(1);
		else if (A == TEXT("IA_Light") || A == TEXT("IA_Jump")) Hud->MenuBuy();
		else if (A == TEXT("IA_Pull") || A == TEXT("IA_Use") || A == TEXT("IA_Tether") || A == TEXT("IA_Pause") || A == TEXT("IA_Roll")) Hud->CloseMenu();
		return;
	}
	// the Drumback (Book Two Chapter I): on its back every face button is its own (guard, blows, the throw, the horn); on
	// foot a PULL while it charges is for its harness ring. A release it took is let go here too
	if (ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->Press(Action, bPressed))
	{
		if (!bPressed) LetGoHeld(A);
		return;
	}
	// part 13: what his hands do while they are full, and LIFT, POUR, SET DOWN, GIVE, KINDLE (LGCarryRuntime.h)
	if (ULGCarry* Cy = ULGCarry::Of(this); Cy && Cy->Press(Action, bPressed))
	{
		if (!bPressed) LetGoHeld(A);
		return;
	}
	// the mandir: sheathed, E and USE answer the place and nothing else; the blows, the chains, the guard, the powers and the
	// hammer wait (moving, jumping and rolling do not)
	if (bSheathed)
	{
		if (A == TEXT("IA_Pull") || A == TEXT("IA_Use") || A == TEXT("IA_Tether"))
		{
			if (bPressed)
				if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>()) Mode->Interact(this);
			return;
		}
		if (A == TEXT("IA_Light") || A == TEXT("IA_Heavy") || A == TEXT("IA_Guard") || A == TEXT("IA_Fury") || A == TEXT("IA_Surge") || A == TEXT("IA_Swap") || A == TEXT("IA_Lock"))
		{
			if (!bPressed) LetGoHeld(A);
			return;
		}
	}
	// (at Mahadev's sthan his blades are put away and no more than that: a button that wants them takes them up)
	if (bPressed && bHolyHands && (A == TEXT("IA_Light") || A == TEXT("IA_Heavy") || A == TEXT("IA_Guard") || A == TEXT("IA_Fury") || A == TEXT("IA_Surge") || A == TEXT("IA_Swap") || A == TEXT("IA_Lock"))) SetHolyHands(false);
	// ember powers: with the guard held 0.15 s or more, L / H / F fire Cinder Maelstrom / Rift Brand / Pyreshard
	// (on cooldown or before the awakening L and H fall through to the normal attack, F to nothing)
	if (bPressed && bGuardHeld && Now - GuardDownAt >= 0.15 && (A == TEXT("IA_Light") || A == TEXT("IA_Heavy") || A == TEXT("IA_Surge")))
	{
		const TCHAR* Power = A == TEXT("IA_Light") ? TEXT("EM") : A == TEXT("IA_Heavy") ? TEXT("ER") : TEXT("EP");
		if (Combo->TryPower(Power)) { Note(*FString::Printf(TEXT("power_%s"), Power)); return; }
		if (A == TEXT("IA_Surge")) return;
	}
	// the hammer out: LIGHT and HEAVY are its blows (the chains' own moves wait until it is put away)
	if (A == TEXT("IA_Swap")) { if (bPressed) ToggleHammer(); return; }
	if (bHammerOut && (A == TEXT("IA_Light") || A == TEXT("IA_Heavy"))) { HammerInput(A == TEXT("IA_Light"), bPressed); return; }
	// (a chain move with the hammer out puts the hammer away first: the chains are never thrown unseen)
	if (bHammerOut && !HammerYieldsTo(FName(*A), bPressed)) return;
	if (A == TEXT("IA_Light")) { if (bPressed) Combo->PressLight(); else Combo->ReleaseLight(); }
	else if (A == TEXT("IA_Heavy")) { if (bPressed) Combo->PressHeavy(); else Combo->ReleaseHeavy(); }
	else if (A == TEXT("IA_Jump")) { bJumpHeld = bPressed; if (bPressed) PressJump(); }
	else if (A == TEXT("IA_Roll")) { if (bPressed) Dodge(); }
	else if (A == TEXT("IA_Shift"))
	{
		// tap Shift rolls, hold sprints; Shift+Q fires Ash Fury
		if (bPressed) { bShiftDown = true; ShiftDownAt = Now; }
		else
		{
			if (bShiftDown && Now - ShiftDownAt < 0.2) Dodge();
			bShiftDown = false;
		}
	}
	else if (A == TEXT("IA_Sprint")) bSprintHeld = bPressed;
	else if (A == TEXT("IA_Walk")) bWalkHeld = bPressed;
	else if (A == TEXT("IA_Guard"))
	{
		if (bPressed && bShiftDown) { if (Combo->ActivateFury()) Note(TEXT("fury_shiftq")); return; }
		if (bPressed && !bGuardHeld) GuardDownAt = Now;
		Guard(bPressed);
	}
	else if (A == TEXT("IA_Fury")) { if (bPressed && Combo->ActivateFury()) Note(TEXT("fury_r")); }
	else if (A == TEXT("IA_Pull")) { if (bPressed) InteractOrPull(); }
	// the phone's own USE and PULL buttons
	else if (A == TEXT("IA_Use")) { if (bPressed) InteractOrPull(1); }
	else if (A == TEXT("IA_Tether")) { if (bPressed) InteractOrPull(2); }
	else if (A == TEXT("IA_Surge")) { if (bPressed) SurgeFire(); }
	else if (A == TEXT("IA_Lock")) { if (bPressed) ToggleLock(); }
	// (the father's sword is a story prop only; 1.0.42: X / D-pad left swap the chains and the Warden's hammer)
	else if (A == TEXT("IA_Pause"))
	{
		// Esc: the move list (the game keeps running underneath)
		if (bPressed)
			if (const APlayerController* PC = Cast<APlayerController>(GetController()))
				if (ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD())) Hud->ToggleMoveList();
	}
	else if (A == TEXT("IA_Sidestep")) { if (bPressed) Sidestep(GetWorldMoveInput().IsNearlyZero() ? GetActorRightVector() : GetWorldMoveInput()); }
	else if (A.StartsWith(TEXT("IA_Tap")) && bPressed)
	{
		// Flicker Step: the same direction twice within 0.25 s
		const int32 Dir = A == TEXT("IA_TapF") ? 0 : A == TEXT("IA_TapB") ? 1 : A == TEXT("IA_TapL") ? 2 : 3;
		if (Now - LastTap[Dir] <= 0.25)
		{
			LastTap[Dir] = -9.0;
			const FRotator Yaw(0.f, GetMoveBasisYaw(), 0.f);
			const FVector Local[4] = { FVector::ForwardVector, FVector::BackwardVector, FVector::LeftVector, FVector::RightVector };
			Sidestep(Yaw.RotateVector(Local[Dir]));
		}
		else LastTap[Dir] = Now;
	}
}

void ALGCharacter::SkipFinger(int32 Finger, bool bDown)
{
	constexpr int32 FirstFinger = 100; // (past the buttons' ids)
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (bDown && bCinematic && !(Mode && Mode->DarshanHolds())) { SkipHeld.Down(FirstFinger + Finger); return; }
	if (!bDown) SkipHeld.Up(FirstFinger + Finger);
	// (the darshan and the mandir take JUMP down and up, as before)
	OnAction(TEXT("IA_Jump"), bDown);
}

void ALGCharacter::TickSkipHold()
{
	// (Arin does not tick while the game is paused: a frame missed is a pause, and a release lost under its menu must not
	// leave a hold that skips the scene by itself afterwards)
	if (GFrameCounter > SkipFrame + 1) SkipHeld.LetGo();
	SkipFrame = GFrameCounter;
	const float FillWas = SkipHeld.Fill();
	const bool bDone = SkipHeld.Step(static_cast<float>(FApp::GetDeltaTime()));
	if (LGCore::SkipHold::BuzzNow(FillWas, SkipHeld.Fill())) LGTouch::Buzz(this, 18, 0.35f); // (a hold, not a tap: it is working)
	if (!bDone) return;
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && !Mode->DarshanHolds())
	{
		UE_LOG(LogLastGod, Log, TEXT("Skip: held %.1f s"), LGCore::SkipHold::HoldSeconds);
		LGTouch::Buzz(this, 40, 0.7f);
		Mode->SkipCinematic();
	}
}

float ALGCharacter::GetMoveBasisYaw() const
{
	return FreeLook.BasisYaw(static_cast<float>(GetControlRotation().Yaw));
}

void ALGCharacter::BeginFreeLook()
{
	if (bCinematic || bMenuOpen || !GetController()) return;
	const FRotator R = GetControlRotation();
	FreeLook.Begin(static_cast<float>(R.Yaw), static_cast<float>(FRotator::NormalizeAxis(R.Pitch)), FPlatformTime::Seconds());
	Note(TEXT("free_look"));
}

void ALGCharacter::EndFreeLook()
{
	if (!FreeLook.Held()) return;
	const FRotator R = GetControlRotation();
	FreeLook.End(static_cast<float>(R.Yaw), static_cast<float>(FRotator::NormalizeAxis(R.Pitch)), FPlatformTime::Seconds());
}

void ALGCharacter::CancelFreeLook()
{
	float Yaw = 0.f, Pitch = 0.f;
	if (FreeLook.Cancel(Yaw, Pitch))
		if (AController* C = GetController()) C->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
}

void ALGCharacter::TickFreeLook()
{
	if (!FreeLook.Active()) return;
	// a scene or a menu takes the camera: free look stops at once, the camera back on Arin's way
	if (bCinematic || bMenuOpen) { CancelFreeLook(); return; }
	float Yaw = 0.f, Pitch = 0.f;
	if (FreeLook.Step(FPlatformTime::Seconds(), Yaw, Pitch))
		if (AController* C = GetController()) C->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
}

FVector ALGCharacter::GetWorldMoveInput() const
{
	const FRotator Yaw(0.f, GetMoveBasisYaw(), 0.f);
	return Yaw.RotateVector(FVector(MoveInput.Y, MoveInput.X, 0.f)).GetClampedToMaxSize(1.f);
}

// ---------------- queries ----------------
bool ALGCharacter::IsGrounded() const
{
	return !GetCharacterMovement()->IsFalling() && ZipLeft <= 0.f && Takeoff <= 0.f;
}

float ALGCharacter::GetHeightAboveGround() const
{
	if (!GetCharacterMovement()->IsFalling()) return 0.f;
	FHitResult Hit;
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Q(TEXT("ArinGround"), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet, Feet - FVector(0, 0, 3000.f), ECC_Visibility, Q)) return (Feet.Z - Hit.ImpactPoint.Z) / 100.f;
	return 0.f;
}

bool ALGCharacter::IsInCombat(float RangeCm) const
{
	return NearestFoe(RangeCm) != nullptr;
}

ALGEnemy* ALGCharacter::NearestFoe(float RangeCm) const
{
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return nullptr;
	ALGEnemy* Best = nullptr;
	float BestD = RangeCm;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		const float D = FVector::Dist2D(E->GetActorLocation(), GetActorLocation());
		if (D < BestD) { BestD = D; Best = E; }
	}
	return Best;
}

AActor* ALGCharacter::GetLockTarget() const
{
	ALGEnemy* E = LockTarget.Get();
	return E && !E->IsDead() ? E : nullptr;
}

bool ALGCharacter::IsFreeToAttack() const
{
	if (Health->IsDead() || DodgeLeft > 0.f || CastLeft > 0.f || StaggerLeft > 0.f || RoarLeft > 0.f || Takeoff > 0.f || ZipLeft > 0.f) return false;
	if (SidestepTime >= 0.f && SidestepTime < SideAttackAfter) return false;
	if (bHardLanding && LandingLeft > 0.f) return false;
	return true;
}

// the chains and the fire come apart: the chains at the raid (the father's blade forged into them), the fire
// (Ember Surge and the ember powers) at the awakening
void ALGCharacter::UnlockTethers()
{
	bTethersUnlocked = true;
	bHatchet = false;
	Combo->SetWeapon(LGCore::EWeapon::Tethers);
	UpdateWeaponVisuals();
}

void ALGCharacter::UnlockFire()
{
	bFireUnlocked = true;
}

void ALGCharacter::UpdateWeaponVisuals()
{
	// (no sword combat; the blade stays a story prop)
	Tethers->SetTethersVisible(bTethersUnlocked && !bHammerOut);
	// (laid on the floor before the shrine: SetWeaponsLaid)
	if (bWeaponsLaid) Tethers->SetTethersVisible(false);
	if (bSheathed || bHolyHands) Tethers->SetTethersVisible(false); // (the mandir: put away while he carries the fire, LGMandirRuntime.cpp; the sthan)
	FatherSword->SetVisibility(bFatherSwordShown); // (in the raid's scene, from his father's hand to the chains)
}

// ---------------- jump, Ember Step, Cinder Drift ----------------
void ALGCharacter::PressJump()
{
	JumpPressedAt = GetWorld()->GetTimeSeconds();
	bJumpBuffered = true;
	bJumpPressedInAir = GetCharacterMovement()->IsFalling();
	if (bJumpPressedInAir) bGlideArmed = true;
	ServeJump();
}

void ALGCharacter::ServeJump()
{
	if (!bJumpBuffered) return;
	if (GetWorld()->GetTimeSeconds() - JumpPressedAt > JumpBuffer) { bJumpBuffered = false; return; }
	if (Health->IsDead() || StaggerLeft > 0.f || CastLeft > 0.f || RoarLeft > 0.f || Takeoff > 0.f || ZipLeft > 0.f) return;
	if ((DodgeLeft > 0.f && DodgeTime < DodgeDuration * 0.7f) || (SidestepTime >= 0.f && SidestepTime < 0.14f) || (bHardLanding && LandingLeft > HardLandTime - 0.2f)) return;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bCanJump = !Move->IsFalling() || (Jumps == 0 && SinceGround <= Coyote);
	// release AIR-08: with Ember Step spent, Space (pressed to glide) no longer cancels the air attack for nothing
	const bool bCanDouble = Move->IsFalling() && Jumps < 2 && AirTime >= DoubleAfter;
	if (!bCanJump && !bCanDouble) return;
	if (!Combo->TryCancel(LGCore::ECancel::Jump)) return;
	if (bCanJump)
	{
		bJumpBuffered = false;
		DodgeLeft = 0.f;
		SidestepTime = -1.f;
		bGuard = false;
		LandingLeft = 0.f;
		bGlideArmed = false;
		Note(TEXT("jump"));
		// coyote time: off a ledge, still a ground jump; jump buffer: pressed in the air, fired on touchdown
		if (Move->IsFalling()) Note(TEXT("coyote"));
		else if (bJumpPressedInAir) Note(TEXT("buffer"));
		bJumpPressedInAir = false;
		if (!Move->IsFalling())
		{
			Takeoff = TakeoffTime; // a 0.05 s crouch, then the leap
			// jump_takeoff: its toes leave the floor at 0.33 s, so start it so they do when the leap fires
			LGAnim::Play(this, TEXT("jump_takeoff"), 0.47f, 0.28f);
		}
		else DoJump();
		return;
	}
	if (bCanDouble)
	{
		// Ember Step: +1.2 m over the point it was pressed
		bJumpBuffered = false;
		bJumpPressedInAir = false;
		Combo->Interrupt();
		// set at once; a deferred LaunchCharacter let one frame of the old fall
		// through, which armed a false glide and over-raised the step
		GetCharacterMovement()->Velocity.Z = DoubleSpeed * 100.f;
		Jumps = 2;
		HoldLeft = 0.f;
		bGlideArmed = true;
		Note(TEXT("double"));
		LGAnim::Play(this, TEXT("jump_double"), 0.6f);
		DoubleZ = PeakSinceDouble = GetActorLocation().Z;
		bDoubleUsed = true;
	}
}

void ALGCharacter::DoJump()
{
	// airborne on this frame, as CharacterMovement's own DoJump does: with the deferred LaunchCharacter the same
	// frame's TickGround saw Arin still walking and reset Jumps to 0, which lost the held-jump boost and the apex
	bLeftByJump = true;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->Velocity.Z = JumpSpeed * 100.f;
	Move->SetMovementMode(MOVE_Falling);
	Jumps = 1;
	HoldLeft = HoldTime;
	AirTime = 0.f;
	bLeftByJump = true;
	PeakZ = TakeoffZ = GetActorLocation().Z;
	bDoubleUsed = false;
	bAirAttackUsed = false;
}

void ALGCharacter::Leap(float SpeedMs)
{
	DoJump();
	GetCharacterMovement()->Velocity.Z = SpeedMs * 100.f;
}

void ALGCharacter::LiftAtLeast(float SpeedMs)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->IsFalling()) Move->Velocity.Z = FMath::Max(Move->Velocity.Z, SpeedMs * 100.f);
}

void ALGCharacter::Zip(const FVector& To, bool bIntoAir, float Seconds)
{
	ZipTo = To;
	ZipLeft = Seconds;
	bZipAir = bIntoAir;
	if (bIntoAir)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Jumps = 1;
		AirTime = DoubleAfter;
		PeakZ = GetActorLocation().Z;
	}
}

void ALGCharacter::HaltForMove(bool bAirMove)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!bAirMove) Move->StopMovementImmediately();
	else Move->Velocity *= FVector(0.35f, 0.35f, 1.f);
	bGuard = false;
	SidestepTime = -1.f;
	if (!bHardLanding) LandingLeft = 0.f;
}

void ALGCharacter::FuryRoar(float Seconds)
{
	RoarLeft = Seconds;
	Immune = FMath::Max(Immune, Seconds);
	DodgeLeft = 0.f;
	StaggerLeft = 0.f;
	bGuard = false;
	GetCharacterMovement()->StopMovementImmediately();
	LGAnim::Play(this, TEXT("roar"), FMath::Max(Seconds, 0.8f));
	ULGFaceComponent::Event(this, LGCore::Face::EEvent::Fury);
}

static TAutoConsoleVariable<int32> CVarFallDeath(TEXT("lg.FallDeath"), 1, TEXT("1.0.49: a fall into a chasm, a pit, past the kill height or from 13 m is Arin's death (LGCore/LGFall.h), the respawn by the gap. 1: the bots and QA tours keep the 1.0.48 rescue; 2: everyone dies (the fall tour); 0: 1.0.48 for everyone (back on his last ground, no landing cost)"));

void ALGCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	if (GetCharacterMovement()->IsFalling() && !bLeftByJump)
	{
		// walked off a ledge: fall, but a jump is still allowed for the coyote window
		Jumps = 0;
		AirTime = 0.f;
		SinceGround = 0.f;
		PeakZ = GetActorLocation().Z;
	}
	bLeftByJump = false;
}

void ALGCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Fall = (PeakZ - GetActorLocation().Z) / 100.f;
	if (Jumps >= 1) LastApex = (PeakZ - TakeoffZ) / 100.f;
	if (bDoubleUsed) LastDoubleGain = (PeakSinceDouble - DoubleZ) / 100.f;
	bDoubleUsed = false;
	Jumps = 0;
	bGliding = false;
	bGlideArmed = false;
	GetCharacterMovement()->GravityScale = GravityRise / EngineGravity;
	const bool bWasPlunge = Combo->GetPlungeSpeed() > 0.f;
	Combo->NotifyLanded();
	LGAudio::StopLoop(GlideLoop, 0.12f);
	// a landing LethalDropM or more under the fall's top is his death (LGCore/LGFall.h); a Starfall is a move, not
	// a fall. The look-ahead (TickFallJudge) usually decided it a moment before, the lens already stopped to watch
	namespace FallR = LGCore::Fall;
	if (!IsFallDying() && !bWasPlunge && !bCinematic && !UsesFallRescue() && FallR::Landing(Fall) == FallR::ELanding::Lethal) BeginFallDeath(TEXT("height"));
	if (IsFallDying())
	{
		LastLandDrop = Fall;
		if (bAirPose) { LGAnim::Stop(this, TEXT("jump_air"), 0.1f); bAirPose = false; }
		GetCharacterMovement()->StopMovementImmediately();
		LGAudio::Event(this, TEXT("land.hard"), GetActorLocation(), 1.f, TEXT("fall_impact"));
		if (LGAnim::Play(this, ReactionFor(-GetActorForwardVector(), true), 2.4f) <= 0.f) LGAnim::Play(this, TEXT("hit"), 1.f);
		CameraRig->AddTrauma(0.6f);
		return;
	}
	// a landing by the fall (a step down is only a step; 4 m or more is the hard one)
	switch (LGCore::LandingTier(bWasPlunge ? 4.f : Fall))
	{
	case LGCore::ELanding::Hard: Note(TEXT("land_hard")); break;
	case LGCore::ELanding::Soft: Note(TEXT("land_soft")); break;
	default: break;
	}
	if (bWasPlunge)
	{
		bAirAttackUsed = false;
		if (bAirPose && AirHoldLeft <= 0.f) { LGAnim::Stop(this, TEXT("jump_air"), 0.1f); bAirPose = false; }
		CameraRig->Landing(0.25f);
		CameraRig->AddTrauma(0.7f);
		return;
	}
	if (bAirPose) { LGAnim::Stop(this, TEXT("jump_air"), 0.1f); bAirPose = false; }
	// A missed throw lands on his back. On a normal dismount he is already
	// crouched in the landing clip. Neither should restart a feet-first jump.
	const ALGDrumback* Mount = ALGDrumback::Find(GetWorld());
	const bool bThrown = Mount && (Mount->GetScene().Phase == LGCore::Drumback::EPhase::ArinThrown || Mount->GoreRecovery());
	const bool bDismount = Mount && Mount->GetScene().Phase == LGCore::Drumback::EPhase::Calm;
	if ((bThrown && LGAnim::Freeze(this, TEXT("Foe_Thrown"))) || (bDismount && LGAnim::IsActive(this, TEXT("jump_land_hard"))))
	{
		bAirAttackUsed = bHardLanding = false;
		LandingLeft = 0.f;
		GetCharacterMovement()->StopMovementImmediately();
		CameraRig->Landing(0.25f);
		if (bThrown) LGAudio::Event(this, TEXT("foe.bodyfall"), GetActorLocation(), 1.f, TEXT("drumback Arin thrown"));
		return;
	}
	// release AIR-07: an air string ends on a soft landing (a hard one stopped Arin dead and locked him for 0.32 s)
	bHardLanding = Fall >= HardLanding && !bAirAttackUsed;
	bAirAttackUsed = false;
	LandingLeft = bHardLanding ? HardLandTime : SoftLandTime;
	// a high landing that does not kill holds him longer and costs health, both by the drop (6 m: 6%, just under
	// 13 m: 35%, never the last of it; lg.FallDeath 0 is 1.0.48, no cost)
	LastLandDrop = Fall;
	LastLandDamage = 0.f;
	if (bHardLanding) { LandingLeft = FMath::Max(LandingLeft, FallR::HardLandSeconds(Fall)); ++HardLandings; }
	if (CVarFallDeath.GetValueOnGameThread() != 0 && Health && !Health->IsDead())
		if (const float Cost = FallR::Damage(Fall, Health->GetHealth(), Health->GetMaxHealth()); Cost > 0.f)
		{
			Health->ApplyDamage(Cost);
			LastLandDamage = Cost;
			LGAudio::Event(this, TEXT("hurt"), GetActorLocation(), 0.8f, TEXT("hard_landing"));
			UE_LOG(LogLastGod, Log, TEXT("Fall: a %.1f m landing, -%.0f health"), Fall, Cost);
		}
	// touchdown is 0.1 s / 0.13 s into the landing captures
	// (nor over a hammer blow: its clip is the hammer's own, not the blades' move)
	if (!Combo->IsAttacking() && !HammerCombo.Busy()) LGAnim::Play(this, bHardLanding ? TEXT("jump_land_hard") : TEXT("jump_land_soft"), bHardLanding ? 0.9f : 0.47f, bHardLanding ? 0.13f : 0.1f);
	if (bHardLanding)
	{
		GetCharacterMovement()->StopMovementImmediately();
		CameraRig->Landing(0.25f);
	}
}

void ALGCharacter::TickAir(float Dt)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	AirTime += Dt;
	SinceGround += Dt;
	PeakZ = FMath::Max(PeakZ, GetActorLocation().Z);
	PeakSinceDouble = FMath::Max(PeakSinceDouble, GetActorLocation().Z);
	const float Vz = Move->Velocity.Z / 100.f;
	// a tap keeps the 1.6 m apex; holding on gets the lighter gravity until HoldLeft runs out
	HoldLeft = bJumpHeld && !Combo->IsAttacking() ? FMath::Max(0.f, HoldLeft - Dt) : 0.f;
	const bool bBoosted = Jumps == 1 && HoldLeft > 0.f && AirTime >= HoldFrom;
	const float Plunge = Combo->GetPlungeSpeed();
	const bool bWantGlide = bJumpHeld && bGlideArmed && !Combo->IsAttacking();
	const bool bWasGliding = bGliding;
	bGliding = Plunge <= 0.f && bWantGlide && Vz < -1.f && AirTime >= GlideAfter && Stamina >= (bGliding ? 0.01f : GlideMinStamina);
	if (bGliding && !bWasGliding) Note(TEXT("glide"));
	if (!bGliding && bWasGliding) LGAudio::StopLoop(GlideLoop, 0.25f);
	if (bGliding) { GlideSeconds += Dt; GlideFallSpeed = -Vz; }
	// (a glide lands soft and its height is no fall: the fall's top follows him down while he glides)
	if (bGliding) PeakZ = GetActorLocation().Z;
	if (Plunge > 0.f)
	{
		Move->GravityScale = 0.f;
		Move->Velocity.Z = -Plunge * 100.f;
	}
	else if (bGliding)
	{
		Move->GravityScale = 0.f;
		Move->Velocity.Z += (-GlideFall * 100.f - Move->Velocity.Z) * FMath::Min(1.f, Dt * GlideEase);
		Stamina = FMath::Max(0.f, Stamina - GlideDrain * Dt);
	}
	else
	{
		float Grav = Vz > 0.f ? GravityRise * (bBoosted ? HoldGravity : 1.f) : GravityFall;
		// release AIR-02: the air-move hang starts near the apex (below 2.5 m/s up): applied over the whole rise it carried
		// jump attacks to 3.4 m and launcher strings to 4 m; jump + L now tops out ~1.9 m, a launcher's follow ~2.2 m
		if (Combo->IsHangingInAir() && Vz <= 2.5f) Grav *= AirMoveGravity;
		Move->GravityScale = Grav / EngineGravity;
	}
	Move->Velocity.Z = FMath::Max(Move->Velocity.Z, -Terminal * 100.f);
	// glide steering is faster (6 m/s)
	Move->MaxWalkSpeed = bGliding ? 600.f : 590.f;
	if (Combo->IsAttacking()) bAirAttackUsed = true;
	// release AIR-03: air control (14 m/s^2 up to 5.9 m/s, CharacterMovement's AirControl), as the JS original steered
	if (!bCinematic && ZipLeft <= 0.f && !Combo->IsAttacking() && !MoveInput.IsNearlyZero()) AddMovementInput(GetWorldMoveInput(), 1.f);
	// release AIR-06: the airborne pose (V10 jump_air, its clip time from the vertical speed) between the takeoff or
	// Ember Step clips and the landing; before, the motion-matched ground pose stood upright in mid-air
	const bool bWantAirPose = !bCinematic && ZipLeft <= 0.f && !Combo->IsAttacking() && !HammerCombo.Busy() && RoarLeft <= 0.f && StaggerLeft <= 0.f && !LGAnim::IsPlaying(this, TEXT("jump_takeoff")) && !LGAnim::IsPlaying(this, TEXT("jump_double"));
	if (bWantAirPose)
	{
		const float PoseVz = bGliding ? 0.f : Vz;
		if (!bAirPose || !LGAnim::IsActive(this, TEXT("jump_air"))) bAirPose = LGAnim::Play(this, TEXT("jump_air"), 1.f, PoseVz) > 0.f;
		else LGAnim::Drive(this, TEXT("jump_air"), PoseVz, 1.f, -1.f, -1.f);
	}
	else if (bAirPose && (Combo->IsAttacking() || HammerCombo.Busy())) bAirPose = false; // the move's own clip replaced it on the slot
}

static TAutoConsoleVariable<int32> CVarAirUpright(TEXT("lg.AirUpright"), 1, TEXT("1.0.49: Arin's body kept upright (yaw only) and in his air pose through the chain swing and a grab; 0 as 1.0.48 (the before run)"));

void ALGCharacter::HoldAirPose(float VzMetres)
{
	if (CVarAirUpright.GetValueOnGameThread() == 0) return;
	AirHoldLeft = 0.15f;
	if (!bAirPose || !LGAnim::IsActive(this, TEXT("jump_air"))) bAirPose = LGAnim::Play(this, TEXT("jump_air"), 1.f, VzMetres) > 0.f;
	else LGAnim::Drive(this, TEXT("jump_air"), VzMetres, 1.f, -1.f, -1.f);
}

void ALGCharacter::TickGround(float Dt)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	SinceGround = 0.f;
	Jumps = 0;
	// a step on each foot plant, by the surface under it and the gait (was: snow every 0.75 m, rolling too)
	LGFootsteps::Tick(this, FootState, Dt, DodgeLeft <= 0.f && SidestepTime < 0.f && !bCinematic && ZipLeft <= 0.f, TEXT("step"));
	const LGCore::MoveSpec* M = Combo->GetCurrentMove();
	const bool bPlanted = PlantLeft > 0.f;
	PlantLeft = FMath::Max(0.f, PlantLeft - Dt);
	const bool bLocked = M || DodgeLeft > 0.f || SidestepTime >= 0.f || StaggerLeft > 0.f || RoarLeft > 0.f || CastLeft > 0.f || (bHardLanding && LandingLeft > 0.f) || bPlanted;
	// the Ember Cyclone can be steered at 2.4 m/s; everything else holds Arin in place
	const bool bCyclone = M && M->bLoop;
	const float Push = static_cast<float>(MoveInput.Size());
	bStroll = bWalkOnly || LGCore::Stride::Strolls(Push, bStroll);
	Move->MaxWalkSpeed = bCyclone ? static_cast<float>(M->MoveSpeed) * 100.f : bGuard ? GuardSpeed : bWalkHeld || bWalkOnly || (bStroll && !bSprintHeld) ? LGCore::Stride::WalkCmS : (bSprintHeld || (bShiftDown && GetWorld()->GetTimeSeconds() - ShiftDownAt >= 0.2)) ? 740.f : 590.f;
	if (const ULGCarry* Cy = ULGCarry::Of(this); Cy && Cy->SpeedCmS() >= 0.f) Move->MaxWalkSpeed = Cy->SpeedCmS(); // (part 13)
	// v0.4: a Drowned's grip or its freezing spray slows him for a moment
	if (SlowLeft > 0.f) { SlowLeft -= Dt; Move->MaxWalkSpeed *= 0.5f; }
	Move->bOrientRotationToMovement = !bGuard && !(LockTarget.IsValid() && MoveInput.IsNearlyZero());
	// from a standstill, input more than 100 degrees off his facing pivots him on his feet (the stepping turn
	// clip) before he sets off, instead of spinning in place; a run that stops plants the feet (the stop clip)
	const float Speed = GetVelocity().Size2D();
	StillTime = Speed < 40.f ? StillTime + Dt : 0.f;
	bool bHold = false;
	// (drake yard: a clip its brawl plays on him, a blow or a grapple, is not cut by the turn or the stop below: the timber's
	// swing had been replaced by stop_run in its first frame, and the throw's twist by turn_r)
	const ALGDrakeFight* YardFight = ALGDrakeFight::Get(GetWorld());
	const bool bBrawlClip = YardFight && YardFight->BrawlSwinging();
	if (TurnLeft > 0.f)
	{
		TurnLeft -= Dt;
		SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, TurnYaw, 640.f * Dt), 0.f));
		bHold = TurnLeft > 0.14f;
	}
	else if (!bLocked && !bBrawlClip && !bGuard && !LockTarget.IsValid() && StillTime > 0.15f && !MoveInput.IsNearlyZero())
	{
		const float Want = static_cast<float>(GetWorldMoveInput().Rotation().Yaw);
		const float Delta = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, Want);
		if (FMath::Abs(Delta) > 100.f)
		{
			TurnYaw = Want;
			TurnLeft = 0.32f;
			bHold = true;
			LGAnim::Play(this, Delta > 0.f ? TEXT("turn_r") : TEXT("turn_l"), 0.4f);
			Note(TEXT("turn"));
		}
	}
	if (!bLocked && !bBrawlClip && MoveInput.IsNearlyZero() && bWasMovingInput && Speed > 420.f)
	{
		LGAnim::Play(this, TEXT("stop_run"), 0.5f);
		Note(TEXT("stop"));
	}
	if (!MoveInput.IsNearlyZero() && LGAnim::IsPlaying(this, TEXT("stop_run"))) LGAnim::Stop(this, TEXT("stop_run"), 0.15f);
	// release AIR-07: moving off cuts the landing clips (Arin ran on in a crouched landing pose)
	if (!MoveInput.IsNearlyZero() && LandingLeft <= 0.f && !M)
	{
		if (LGAnim::IsPlaying(this, TEXT("jump_land_soft"))) LGAnim::Stop(this, TEXT("jump_land_soft"), 0.15f);
		if (LGAnim::IsPlaying(this, TEXT("jump_land_hard"))) LGAnim::Stop(this, TEXT("jump_land_hard"), 0.2f);
	}
	// (the Rimegorge air tour: the chain swing flies him, not a fall, so this ground tick ran under the swing and
	// stopped the air pose the swing asked for each frame: 0.6 s standing in the air on the second chain. A pose someone is
	// holding (HoldAirPose) stays until they let go)
	if (bAirPose && AirHoldLeft <= 0.f) { LGAnim::Stop(this, TEXT("jump_air"), 0.1f); bAirPose = false; }
	bWasMovingInput = !MoveInput.IsNearlyZero();
	if ((!bLocked || bCyclone) && !bHold && !bCinematic && !MoveInput.IsNearlyZero())
		AddMovementInput(bCyclone ? GetWorldMoveInput() : GetWorldMoveInput().GetSafeNormal() * LGCore::Stride::Share(Push, bStroll || bGuard || bWalkHeld), 1.f);
	// locked on and still, or guarding: Arin turns to his foe
	if (const AActor* T = GetLockTarget())
		if (MoveInput.IsNearlyZero() || bGuard)
			SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, (T->GetActorLocation() - GetActorLocation()).Rotation().Yaw, FMath::RadiansToDegrees(8.f) * Dt), 0.f));
}

// ---------------- defense ----------------
void ALGCharacter::PerfectDodgeCheck()
{
	// rolling or sidestepping in the last 0.26 s of a wind-up or the first 0.06 s of a strike
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Foes) return;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		const bool bLate = (E->GetFoeState() == ELGFoeState::Windup && E->GetStateTimer() < 0.26f) || (E->GetFoeState() == ELGFoeState::Strike && E->GetAttackTime() < 0.06f);
		if (!bLate || FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) >= (E->IsHeavySwing() ? 560.f : 360.f)) continue;
		E->Punish();
		// (LGCore/LGFoeBrain.h rule 3: and the breather the header always promised)
		if (E->Rule(LGCore::FoeBrain::Openings)) if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->DelayAttacks(LGCore::FoeBrain::PerfectBreather);
		Note(TEXT("slip"));
		Stamina = FMath::Min(100.f, Stamina + 20.f);
		Combo->AddFury(FuryPerfect);
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->SlowMotion(0.3f, 0.5f);
		return;
	}
}

// DODGE is lit this moment (LGHelp::DodgeCalls, ULGTouchWidget::AskDodge). A light that asks for a roll he is too tired
// for lies: who had only tapped ATTACK read "Tap DODGE when it lights up", tapped it, stood still and was hit
static bool DodgeAskedNow(const UObject* Ctx)
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(Ctx, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr;
	return T && T->IsDodgeAsked();
}

void ALGCharacter::Dodge()
{
	if (Health->IsDead() || DodgeLeft > 0.f || (Stamina < DodgeCost && !DodgeAskedNow(this)) || !IsGrounded() || RoarLeft > 0.f || ZipLeft > 0.f) return;
	if (bHardLanding && LandingLeft > HardLandTime - HardLandRollAfter) return;
	if (StaggerLeft > 0.f)
	{
		// (lg.DodgeCalls): a DODGE pressed while he still reels was lost, and his player pressed the right button in
		// vain: it is kept, and he rolls as the reeling ends (LGCore::Help::KeptAt)
		if (LGHelp::DodgeCalls())
			PendingDodgeAt = LGCore::Help::KeptAt(PendingDodgeAt, GetWorld()->GetTimeSeconds(), StaggerLeft, bServingPending, LGCore::Help::KeepDodge(StaggerLeft, bSeized || bCinematic, LGHelp::For(this)));
		return;
	}
	if (!Combo->TryCancel(LGCore::ECancel::Dodge)) { if (!bServingPending) PendingDodgeAt = GetWorld()->GetTimeSeconds(); return; }
	PendingDodgeAt = -9.0;
	Note(TEXT("roll"));
	Stamina = FMath::Max(0.f, Stamina - DodgeCost);
	PerfectDodgeCheck();
	CastLeft = 0.f;
	SidestepTime = -1.f;
	bGuard = false;
	LandingLeft = 0.f;
	GetCharacterMovement()->StopMovementImmediately();
	DodgeLeft = DodgeDuration;
	DodgeTime = 0.f;
	Immune = FMath::Max(Immune, DodgeInvincible);
	const FVector In = GetWorldMoveInput();
	DodgeDir = In.IsNearlyZero() ? GetActorForwardVector() : In.GetSafeNormal();
	if (const AActor* Face = FootEvadeFace.Get())
	{
		// (r4: on his feet, facing the man: the hop to the side he goes, or the nearer side for a step straight back or in)
		const FVector To = ((Face->GetActorLocation() - GetActorLocation()) * FVector(1.f, 1.f, 0.f)).GetSafeNormal();
		if (!To.IsNearlyZero()) SetActorRotation(To.Rotation());
		LGAnim::Play(this, FVector::DotProduct(DodgeDir, GetActorRightVector()) >= 0.f ? TEXT("sidestep_r") : TEXT("sidestep_l"), 0.55f, 0.08f);
		return;
	}
	SetActorRotation(DodgeDir.Rotation());
	LGAnim::Play(this, TEXT("roll"), DodgeDuration);
}

void ALGCharacter::Sidestep(const FVector& Dir)
{
	if (Health->IsDead() || !IsGrounded() || DodgeLeft > 0.f || SidestepTime >= 0.f || StaggerLeft > 0.f || RoarLeft > 0.f || ZipLeft > 0.f || Stamina < SideCost) return;
	if (bHardLanding && LandingLeft > HardLandTime - HardLandRollAfter) return;
	if (!Combo->TryCancel(LGCore::ECancel::Dodge)) { if (!bServingPending) { PendingSideAt = GetWorld()->GetTimeSeconds(); PendingSideDir = Dir; } return; }
	PendingSideAt = -9.0;
	Note(TEXT("sidestep"));
	Stamina -= SideCost;
	PerfectDodgeCheck();
	CastLeft = 0.f;
	bGuard = false;
	LandingLeft = 0.f;
	GetCharacterMovement()->StopMovementImmediately();
	SidestepTime = 0.f;
	SidestepDir = Dir.GetSafeNormal2D();
	Immune = FMath::Max(Immune, SideImmuneTo);
	// keeps facing (strafes) when a foe is near
	if (!NearestFoe(900.f)) SetActorRotation(SidestepDir.Rotation());
	// the captured side hop (lift-off 0.13 s, touchdown 0.23 s), from just before lift-off
	LGAnim::Play(this, FVector::DotProduct(SidestepDir, GetActorRightVector()) >= 0.f ? TEXT("sidestep_r") : TEXT("sidestep_l"), 0.4f, 0.08f);
}

void ALGCharacter::Guard(bool bOn)
{
	bGuardHeld = bOn;
	if (!bOn) { bGuard = false; return; }
	if (Health->IsDead() || !IsGrounded()) return;
	if (!Combo->TryCancel(LGCore::ECancel::Block)) { if (!bServingPending) PendingGuardAt = GetWorld()->GetTimeSeconds(); return; }
	PendingGuardAt = -9.0;
	const double Now = GetWorld()->GetTimeSeconds();
	// a press opens the parry window (not when mashed)
	// (Warrior's window is tighter, Story keeps 0.2 s)
	if (Now - LastGuardPress >= ParryLockout) ParryUntil = Now + LGCore::Difficulty::ParryWindow(ULGSaveSubsystem::Difficulty(this), ParryWindow);
	LastGuardPress = Now;
	// the guard turns to meet the blow that is coming soonest
	if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
	{
		ALGEnemy* Soonest = nullptr;
		float Best = 1e9f;
		for (ALGEnemy* E : Foes->GetAlive())
		{
			if (E->IsAirborne() || !E->IsPressing() || FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) >= 360.f) continue;
			const float When = E->GetFoeState() == ELGFoeState::Strike ? -1.f : E->GetStateTimer();
			if (When < Best) { Best = When; Soonest = E; }
		}
		if (Soonest) SetActorRotation(FRotator(0.f, (Soonest->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
	}
}

void ALGCharacter::Parry(ALGEnemy* Enemy)
{
	Enemy->Parried(GetActorLocation(), ParryStagger);
	Note(TEXT("parry"));
	ParryUntil = -9.0;
	Stamina = FMath::Min(100.f, Stamina + 10.f);
	Combo->AddFury(FuryParry);
	if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>())
	{
		Stop->Freeze(this, Enemy, 0.08f);
		Stop->SlowMotion(0.35f, 0.3f);
	}
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->DelayAttacks(0.8f);
	// (rule 1: one parry meets a pair: the second blow, up to 0.3 s behind, slides off)
	if (Enemy->Rule(LGCore::FoeBrain::Turns)) Immune = FMath::Max(Immune, LGCore::FoeBrain::ParryImmune);
	// (rule 6: a parry is a guard that came in time; the foe reels before it can note it itself)
	if (ULGAttackTokenSubsystem* Reads = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Reads && Enemy->Rule(LGCore::FoeBrain::Habits)) Reads->Habit.Note(LGCore::FoeBrain::EAnswer::Guard);
	if (Enemy->Rule(LGCore::FoeBrain::Tells)) LGTouch::Buzz(this, 45, 0.9f);
	CameraRig->Impact(0.5f, 0.f, 0.2f, 0.2f);
}

void ALGCharacter::Block(float Amount, ALGEnemy* Enemy)
{
	const FVector Dir = (GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
	Note(TEXT("block"));
	Enemy->NoteLanded();
	if (Enemy->Rule(LGCore::FoeBrain::Tells)) LGTouch::Buzz(this, 25, 0.4f);
	Stamina -= Enemy->IsBoss() ? GuardHeavyCost : GuardCost;
	KnockVel = Dir * GuardSlide * 1200.f;
	Health->ApplyDamage(FMath::Max(1.f, FMath::RoundToFloat(Amount * GuardChip)));
	if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(this, Enemy, 0.05f);
	// a blocked blow strikes sparks off the guard, never blood
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		FX->Spawn(TEXT("guardSpark"), GetActorLocation() + FVector(0.f, 0.f, 45.f) - Dir * 45.f, (-Dir).Rotation(), 0.f, 1.f);
	if (Stamina <= 0.f)
	{
		// guard break
		Stamina = 0.f;
		bGuard = false;
		Note(TEXT("guard_break"));
		StaggerLeft = GuardBreakStagger;
	}
	if (Health->IsDead()) Defeated(Dir);
}

// a blow from the front 120 degrees is parried (Q just before it) or blocked (Q held). A timed
// Q wins over the tail of a roll's or a zip's immunity (not while rolling), so the parry is never wasted.
void ALGCharacter::ReceiveEnemyHit(ALGEnemy* From, float Amount, bool bUnblockable, bool bDefaultFlinch)
{
	if (Health->IsDead()) return;
	if (bSeized && From && !From->InBossMove() && From->Rule(LGCore::FoeBrain::Turns)) return; // (rule 1: lifted by a boss's grab he can answer nobody else)
	// 1.0.29 (lg.R37Combat): every foe blow lands through the chapter curve and the P8 caps (12% / 25% / 30% of Arin's
	// maximum health) before guard chip or Fury cut it further
	Amount = ALGEnemy::CurveBlow(this, From, Amount, bUnblockable, Health->GetMaxHealth());
	// the quiet help after a defeat, where the fight asks for it (LGCore/LGHelp.h)
	Amount = LGHelp::Blow(this, Amount, Health->GetHealth(), Health->GetMaxHealth());
#if !UE_BUILD_SHIPPING
	UE_LOG(LogLastGod, Log, TEXT("ArinHit: %s for %.0f%s (health %.0f, guard %d, immune %.2f), %s's %s"), From ? *From->GetName() : TEXT("-"), Amount, bUnblockable ? TEXT(" unblockable") : TEXT(""), Health->GetHealth(), bGuard ? 1 : 0, Immune,
		From ? *StaticEnum<ELGFoeKind>()->GetNameStringByValue(static_cast<int64>(From->GetKind())) : TEXT("nobody"), From ? *From->GetKindAttack().ToString() : TEXT("-"));
#endif
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bFront = From && !bUnblockable && IsGrounded() && !Combo->IsAttacking() && DodgeLeft <= 0.f &&
		FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, (From->GetActorLocation() - GetActorLocation()).Rotation().Yaw)) < GuardArcDeg;
	if (bFront && Now <= ParryUntil) { Parry(From); return; }
	if (Immune > 0.f) return;
	if (ULGCarry* Cy = ULGCarry::Of(this); Cy && Cy->TakesHit(From, Amount, bUnblockable)) return; // (part 13: over the pot)
	if (bFront && bGuard) { Block(Amount, From); return; }
	if (From) { From->NoteLanded(); if (From->Rule(LGCore::FoeBrain::Tells)) LGTouch::Buzz(this, 70, 0.8f); }
	Combo->ResetCombo();
	const FVector Dir = From ? (GetActorLocation() - From->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	// Arin bleeds red from a blow that lands (a parry or a block above shows sparks, never blood); the
	// spurt leaves the wound toward his foe, away from the camera behind him
	if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		FX->SpawnHit(TEXT("Arin"), this, GetActorLocation() + FVector(0.f, 0.f, 35.f) - Dir * 25.f, -Dir, Amount / FMath::Max(1.f, Health->GetMaxHealth()));
	if (Combo->IsFuryActive())
	{
		// Ash Fury: blows still hurt (less) but nothing staggers Arin
		Health->ApplyDamage(FMath::Max(1.f, FMath::RoundToFloat(Amount * FuryTaken)));
		Immune = 0.35f;
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(this, From, 0.05f);
	}
	else
	{
		Health->ApplyDamage(Amount);
		StaggerLeft = 0.43f;
		Combo->Interrupt();
		CastLeft = 0.f;
		Immune = 0.6f;
		bGuard = false;
		SidestepTime = -1.f;
		ZipLeft = 0.f;
		Combo->AddFury(Amount * FuryGainTaken);
		UCharacterMovementComponent* Move = GetCharacterMovement();
		Move->StopMovementImmediately();
		if (Move->IsFalling()) Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 100.f); // knocked out of the air
		// (a hammer blow carries through a hit, LGHammerRuntime: its swing stays on his body and he holds his
		// ground. The flinch replaced the swing's clip while the blow still landed 0.2 s later, run hm3)
		const bool bArmoured = HammerCombo.Busy();
		KnockVel = bArmoured ? FVector::ZeroVector : Dir * 340.f;
		// the reaction follows the blow (front, back, left, right)
		if (bDefaultFlinch)
		{
			if (!bArmoured && LGAnim::Play(this, ReactionFor(Dir, false), 0.5f) <= 0.f) LGAnim::Play(this, TEXT("hit"), 0.43f);
		}
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(this, From, 0.08f);
		CameraRig->AddTrauma(0.58f);
		CameraRig->FovKick(1.2f);
	}
	Note(TEXT("hurt"));
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Flash[0] = 1.f;
	if (Health->IsDead()) Defeated(Dir);
}

// ---------------- the rest of the kit ----------------
void ALGCharacter::SurgeFire()
{
	if (Health->IsDead() || DodgeLeft > 0.f || StaggerLeft > 0.f || !IsGrounded() || RoarLeft > 0.f || ZipLeft > 0.f) { LGWater::KeepFire(this); return; }
	if (!bFireUnlocked || FireCooldown > 0.f) return;
	Note(TEXT("surge"));
	Combo->Interrupt();
	bGuard = false;
	SidestepTime = -1.f;
	GetCharacterMovement()->StopMovementImmediately();
	CastLeft = 0.65f;
	bCastIsFire = true;
	FireCooldown = 4.5f;
	// soft aim: a burnable (the briar gate's nearest point) in front of Arin, nearer than any foe, turns him to it, so
	// FIRE beside the wall burns as it does from 10 m back; with a foe nearer, the foe as before
	const ALGEnemy* AimFoe = NearestFoe(1200.f);
	FVector BurnAt;
	if (ALGPuzzleActor::NearestBurnable(this, BurnAt, LGCore::BurnAim::MaxReachM, !AimFoe) && (!AimFoe || FVector::Dist2D(BurnAt, GetActorLocation()) <= FVector::Dist2D(AimFoe->GetActorLocation(), GetActorLocation())))
		SetActorRotation(FRotator(0.f, (BurnAt - GetActorLocation()).Rotation().Yaw, 0.f));
	else if (AimFoe) SetActorRotation(FRotator(0.f, (AimFoe->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
	LGAnim::Play(this, TEXT("cast"), 0.65f);
	// (FIRE showed no visible effect): the flame itself, thrown from his hands along his facing, and a warm
	// flash at the screen's edge. Drawn from spheres and the HUD, not Niagara, so it shows on LowEnd too (LGSurgeFX.h)
	{
		const float Strength = Combo->IsFuryActive() ? 1.4f : 1.f;
		ALGSurgeBlast::Spawn(GetWorld(), GetActorLocation() + GetActorForwardVector() * 60.f + FVector(0.f, 0.f, 30.f), GetActorForwardVector(), 1200.f, Strength, AimFoe ? static_cast<float>(FVector::Dist2D(AimFoe->GetActorLocation(), GetActorLocation())) : 0.f, GetMesh());
		if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Prog->Flash[3] = 1.f;
		++SurgeFlames;
	}
	// a cone of fire 12 m ahead, 48 damage
	int32 Flares = 0;
	if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
		for (ALGEnemy* E : Foes->GetAlive())
		{
			const FVector To = E->GetActorLocation() - GetActorLocation();
			if (To.Size2D() < 1200.f && FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, To.Rotation().Yaw)) < FMath::RadiansToDegrees(0.65f))
			{
				FLGHit Hit;
				Hit.Damage = 48.f;
				Hit.Source = ELGSource::Fire;
				Hit.bReact = false;
				Hit.MoveId = TEXT("surge");
				Hit.From = GetActorLocation();
				Hit.Contact = E->GetActorLocation();
				Hit.HitStop = 0.07f;
				E->ReceiveHit(Hit);
				// the hit flash and the burn on the foe
				ALGBurnFlame::Spawn(GetWorld(), E->GetActorLocation() + FVector(0.f, 0.f, 90.f), 1.f, 1.6f, E->GetMesh(), E != AimFoe && Flares++ < 3 ? static_cast<float>(To.Size2D()) * 0.00043f : -1.f); // (a tall tongue behind him as the front gets there; at the nearest the wave's own surge stands up)
			}
		}
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>()) Mode->SurgeAt(GetActorLocation(), GetActorRotation().Yaw);
}

void ALGCharacter::ToggleLock()
{
	if (LockTarget.IsValid()) { LockTarget.Reset(); LGAudio::Event(this, TEXT("ui.lock_off"), GetActorLocation(), 1.f); }
	else
	{
		LockTarget = NearestFoe(2500.f);
		if (LockTarget.IsValid()) { Note(TEXT("lock")); LGAudio::Event(this, TEXT("ui.lock_on"), GetActorLocation(), 1.f); }
	}
	CameraRig->SetLockTarget(LockTarget.Get());
}

bool ALGCharacter::SwitchLock(float Dir)
{
	// (players:  "lock-on feels slow"): a sideways flick moves the lock to the nearest foe on that side of the
	// view (the smallest turn that way, within 25 m)
	ALGEnemy* Cur = LockTarget.Get();
	const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	if (!Cur || !Foes || FMath::IsNearlyZero(Dir)) return false;
	const float ViewYaw = GetControlRotation().Yaw;
	const float CurOff = FMath::FindDeltaAngleDegrees(ViewYaw, (Cur->GetActorLocation() - GetActorLocation()).Rotation().Yaw);
	// (yaw grows clockwise seen from above: a foe to the right has the larger offset; LGCore::NextLock picks)
	TArray<ALGEnemy*> Cands;
	std::vector<float> Offs;
	for (ALGEnemy* E : Foes->GetAlive())
	{
		if (E == Cur || E->IsOutOfAim() || FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) > 2500.f) continue;
		Cands.Add(E);
		Offs.push_back(FMath::FindDeltaAngleDegrees(ViewYaw, (E->GetActorLocation() - GetActorLocation()).Rotation().Yaw));
	}
	const int Pick = LGCore::NextLock(Offs, CurOff, Dir);
	ALGEnemy* Best = Cands.IsValidIndex(Pick) ? Cands[Pick] : nullptr;
	if (!Best) return false;
	LockTarget = Best;
	CameraRig->SetLockTarget(Best);
	Note(TEXT("lock_switch"));
	LGAudio::Event(this, TEXT("ui.lock_on"), GetActorLocation(), 1.f);
	return true;
}

bool ALGCharacter::WantsAutoFrame() const
{
	if (!LGTouch::IsOn() || LockTarget.IsValid() || bCinematic || bMenuOpen) return false;
	// (on the Drumback's back the view is the ride's own, ALGDrumback::TickView)
	if (const ALGDrumback* Db = ALGDrumback::Find(GetWorld()); Db && Db->HoldsArin()) return false;
	const ULGSaveSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	return !S || !S->GetSettings() || S->GetSettings()->bAutoCamera;
}

bool ALGCharacter::FallBackToSafeGround()
{
	if (!bHasSafe || !Health || Health->IsDead() || bCinematic) return false;
	const float Cost = Health->GetMaxHealth() * 0.15f;
	if (Health->GetHealth() <= Cost) return false;
	Health->ApplyDamage(Cost);
	// (set down only where his body stands clear, LGSolid::Place)
	LGSolid::Place(this, LastSafe + FVector(0.f, 0.f, 20.f));
	GetCharacterMovement()->StopMovementImmediately();
	Immune = FMath::Max(Immune, 1.0f);
	++FallBacks;
	Note(TEXT("fall_back"));
	LGAudio::Event(this, TEXT("ui.stamina_empty"), GetActorLocation(), 1.f, TEXT("fell"));
	UE_LOG(LogLastGod, Log, TEXT("Fall: Arin back on his last ground at %s (-%.0f health)"), *LastSafe.ToCompactString(), Cost);
	return true;
}

bool ALGCharacter::UsesFallRescue() const
{
	const int32 V = CVarFallDeath.GetValueOnGameThread();
	if (V <= 0) return true;
	if (V >= 2) return false;
	const ALGGameMode* M = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	return (M && M->IsAutomated()) || ULGTutorialSubsystem::IsAutomatedRun();
}

bool ALGCharacter::FellOutOfPlay(const TCHAR* Why)
{
	if (IsFallDying()) return true;
	if (UsesFallRescue()) return FallBackToSafeGround();
	BeginFallDeath(Why);
	return IsFallDying();
}

void ALGCharacter::BeginFallDeath(const TCHAR* Why)
{
	namespace F = LGCore::Fall;
	if (IsFallDying() || !Health || Health->IsDead()) return;
	FallDeathT = 0.f;
	bFallDefeatSent = false;
	FallWhy = Why;
	++FallDeaths;
	const FVector P = GetActorLocation();
	FallFrom = P;
	// where he comes back: the ground he left (the rim of the hole he fell into), backed off its edge, on ground near its
	// height and clear of rock; that ground itself when the backed-off spot is none of these
	bFallGap = false;
	if (bHasSafe)
	{
		const FVector Safe = bFallTrap ? FallSafe : LastSafe;
		float X = 0.f, Y = 0.f;
		F::BackFromEdge(static_cast<float>(Safe.X) / 100.f, static_cast<float>(Safe.Y) / 100.f, static_cast<float>(P.X) / 100.f, static_cast<float>(P.Y) / 100.f, X, Y);
		FVector Want(X * 100.f, Y * 100.f, Safe.Z);
		const float Half = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFallGap), false, this);
		FHitResult G;
		const bool bGround = GetWorld()->LineTraceSingleByChannel(G, Want + FVector(0.f, 0.f, 150.f), Want - FVector(0.f, 0.f, Half + 250.f), ECC_Pawn, Q)
			&& G.ImpactNormal.Z > 0.7f && !Cast<APawn>(G.GetActor()) && FMath::Abs(G.ImpactPoint.Z + Half - Safe.Z) < 120.f;
		if (bGround) Want.Z = G.ImpactPoint.Z + Half + 2.f;
		if (!bGround || LGSolid::Blocked(this, Want)) Want = Safe;
		FallGapAt = Want;
		FallGapYaw = FVector::Dist2D(P, Safe) > 5.f ? static_cast<float>((P - Safe).GetSafeNormal2D().Rotation().Yaw) : static_cast<float>(GetActorRotation().Yaw);
		bFallGap = true;
	}
	// no control from here: no steering back to the edge, no jump, no glide
	UCharacterMovementComponent* Move = GetCharacterMovement();
	FallAirControl = Move->AirControl;
	Move->AirControl = 0.f;
	MoveInput = FVector2D::ZeroVector;
	bBotMove = false;
	bJumpHeld = bGliding = bGlideArmed = bJumpBuffered = false;
	LGAudio::StopLoop(GlideLoop, 0.12f);
	Combo->Interrupt();
	Note(TEXT("fall_death"));
	UE_LOG(LogLastGod, Log, TEXT("Fall: Arin's death (%s) at %s, %.1f m under the ground he left; back at %s"), Why, *P.ToCompactString(),
		bHasSafe ? static_cast<float>((bFallTrap ? FallSafe : LastSafe).Z - P.Z) / 100.f : 0.f, bFallGap ? *FallGapAt.ToCompactString() : TEXT("the checkpoint"));
}

void ALGCharacter::TickFallDeath(float Dt)
{
	namespace F = LGCore::Fall;
	if (FallDeathT < 0.f) return;
	const float Was = FallDeathT;
	FallDeathT += Dt;
	MoveInput = FVector2D::ZeroVector;
	if (Was < F::CryAtS && FallDeathT >= F::CryAtS) LGAudio::Event(this, TEXT("hurt"), GetActorLocation(), 1.f, TEXT("fall_cry"));
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (Was < F::FadeAtS && FallDeathT >= F::FadeAtS && PC && PC->PlayerCameraManager)
		PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, F::FadeS, FLinearColor::Black, false, true);
	if (FallDeathT >= F::DefeatAtS)
	{
		// (he stays where the dark took him; the game mode's defeat: the death page, or the bots' respawn)
		FallDeathT = -1.f;
		bFallDefeatSent = true;
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		if (ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>()) M->OnArinDefeated();
	}
}

void ALGCharacter::TickFallJudge(float Dt, float Half, const FVector& P)
{
	namespace F = LGCore::Fall;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (IsFallDying() || !Move->IsFalling() || bGliding || bSeized || UsesFallRescue() || !Health || Health->IsDead()) { VoidTime = 0.f; bFallBodySaid = false; return; }
	const float Vz = static_cast<float>(Move->Velocity.Z) / 100.f;
	const float G = FMath::Max(1.f, static_cast<float>(-GetWorld()->GetGravityZ()) * Move->GravityScale / 100.f);
	const float R = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.8f : 30.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGFallJudge), false, this);
	// a body in the way of either trace below is left out and the trace made again
	// (LGCore::Fall::SolidPastBodies). Both stopped on a pawn's capsule and read it as nothing there: over a living foe for
	// 0.15 s, 4 m or more under the ground he left (a walk off a ledge 8.6 m over a raider, a Kindling Dive from 8.1 m, a
	// Starfall from 9.0 m), he died "chasm" in mid-air over solid ground. Only the ground past the body counts: a foe
	// falling beside him into a real chasm has none under it
	const AActor* BodyMet = nullptr;
	// along his path (his feet, as thrown, for VoidLookS): the first thing he would land on
	float TLand = -1.f, LandZ = 0.f;
	FVector Prev = P - FVector(0.f, 0.f, Half - R);
	constexpr int32 Steps = 12;
	for (int32 K = 1; K <= Steps; ++K)
	{
		const float T = F::VoidLookS * K / Steps;
		const FVector Next(P.X + Move->Velocity.X * T, P.Y + Move->Velocity.Y * T, F::PathZ(static_cast<float>(P.Z) / 100.f, Vz, G, T) * 100.f - (Half - R));
		FHitResult H;
		const bool bSolid = F::SolidPastBodies([&](int32)
		{
			if (!GetWorld()->SweepSingleByChannel(H, Prev, Next, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(R), Q)) return F::EMet::Nothing;
			if (!Cast<APawn>(H.GetActor())) return F::EMet::Solid;
			BodyMet = H.GetActor();
			Q.AddIgnoredActor(H.GetActor());
			return F::EMet::Body;
		});
		if (bSolid && H.ImpactNormal.Z > 0.5f)
		{
			TLand = F::VoidLookS * (K - 1 + H.Time) / Steps;
			LandZ = static_cast<float>(H.ImpactPoint.Z);
			break;
		}
		Prev = Next;
	}
	// a landing that kills, close enough that nothing he does can change it: the lens stops and watches
	if (TLand >= 0.f && F::ImpactDue((PeakZ - (LandZ + Half)) / 100.f, TLand, bGliding) && Combo->GetPlungeSpeed() <= 0.f)
	{
		BeginFallDeath(TEXT("height"));
		return;
	}
	FHitResult Under;
	const bool bUnder = F::SolidPastBodies([&](int32)
	{
		if (!GetWorld()->LineTraceSingleByChannel(Under, P, P - FVector(0.f, 0.f, Half + F::VoidProbeM * 100.f), ECC_Pawn, Q)) return F::EMet::Nothing;
		if (!Cast<APawn>(Under.GetActor())) return F::EMet::Solid;
		BodyMet = Under.GetActor();
		Q.AddIgnoredActor(Under.GetActor());
		return F::EMet::Body;
	});
	const float BelowEdge = bHasSafe ? static_cast<float>((bFallTrap ? FallSafe : LastSafe).Z - P.Z) / 100.f : 0.f;
	const bool bVoid = F::Void(true, bGliding, Vz, BelowEdge, TLand >= 0.f, bUnder);
	// (said once a fall, for the next run's proof: he is deep and fast enough for the void's count, a body lay in a trace,
	// and there is ground past it)
	if (BodyMet && !bVoid && !bFallBodySaid && F::Void(true, bGliding, Vz, BelowEdge, false, false))
	{
		bFallBodySaid = true;
		UE_LOG(LogLastGod, Log, TEXT("Fall: %s under Arin's fall at %s, %.1f m under the ground he left: the ground past it counts, no chasm"), *BodyMet->GetName(), *P.ToCompactString(), BelowEdge);
	}
	VoidTime = bVoid ? VoidTime + Dt : 0.f;
	if (VoidTime >= 0.15f) BeginFallDeath(TEXT("chasm"));
}

void ALGCharacter::DropForQA(float Metres)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->StopMovementImmediately();
	LGSolid::Place(this, GetActorLocation() + FVector(0.f, 0.f, Metres * 100.f), nullptr, 0.f);
	bLeftByJump = true;
	Move->SetMovementMode(MOVE_Falling);
	Jumps = 2;
	AirTime = 1.f;
	PeakZ = FallTopZ = static_cast<float>(GetActorLocation().Z);
}

void ALGCharacter::FallFromHere()
{
	PeakZ = FallTopZ = static_cast<float>(GetActorLocation().Z);
}

void ALGCharacter::ForgetFallsForQA()
{
	// (the Rimegorge fall tour: the air tour before it, with the bots' rescue on, left a 26.6 m fall's "way back" 120 m off;
	// the drop then came back there, not where it began)
	bFallTrap = bInPit = false;
	PitStuckTime = PitPushTime = VoidTime = TrappedTime = 0.f;
	PeakZ = FallTopZ = static_cast<float>(GetActorLocation().Z);
	SafeTimer = 0.f;
}

bool ALGCharacter::TakeFallGap(FVector& At, float& Yaw)
{
	if (!bFallGap) return false;
	bFallGap = false;
	At = FallGapAt;
	Yaw = FallGapYaw;
	return true;
}

int32 ALGCharacter::GetPullsLanded() const
{
	return Combo ? Combo->GetPullsLanded() : 0;
}

int32 ALGCharacter::GetPullsStarted() const
{
	return Combo ? Combo->GetPullsStarted() : 0;
}

void ALGCharacter::BotLockOn(ALGEnemy* Target)
{
	LockTarget = Target;
	CameraRig->SetLockTarget(Target);
}

void ALGCharacter::SwapWeapon()
{
	if (!bTethersUnlocked || !IsFreeToAttack() || Combo->IsAttacking() || DodgeLeft > 0.f) return;
	Combo->SetWeapon(Combo->GetWeapon() == LGCore::EWeapon::Tethers ? LGCore::EWeapon::Sword : LGCore::EWeapon::Tethers);
	LGAudio::Event(this, TEXT("ui.weapon_swap"), GetActorLocation(), 1.f);
	UpdateWeaponVisuals();
}

void ALGCharacter::InteractOrPull(uint8 Press)
{
	// USE never throws a chain; PULL never answers a prompt the phone calls USE (the father, a chest, a door)
	FString PromptNow;
	if (const ALGGameMode* GM = GetWorld()->GetAuthGameMode<ALGGameMode>()) PromptNow = GM->GetPrompt().ToString();
	const bool bPromptPull = !PromptNow.IsEmpty() && LGCore::PhoneButtonForE(TCHAR_TO_UTF8(*PromptNow.ToLower())) == "PULL";
	const bool bNoChain = Press == 1;
	const bool bNoUse = bPreferPull || (Press == 2 && !PromptNow.IsEmpty() && !bPromptPull);
	// the PULL practice counts the press itself (the gate's taps reached PULL but the step still waited out two
	// 20 s timeouts on every screen, whatever the chain then did: 6-8 taps, 35-49 s)
	if (bPreferPull) ++PracticePullPresses;
	// a glowing Wickeye lens takes the press before a chest, a stone, a grab or a chapter's E (the window is 0.8 s)
	if (ALGEnemy::R36Combat() && Combo && !bNoChain)
	{
		bool bWeak = false;
		if (const ALGEnemy* M = Combo->GetPullMarker(bWeak); M && M->IsLensOpen())
		{
			// (the sword in hand has no PULL: the chains answer the lens anyway, as the weapon swap would)
			const bool bSword = Combo->GetWeapon() != LGCore::EWeapon::Tethers;
			if (bSword && HasTethers()) Combo->SetWeapon(LGCore::EWeapon::Tethers);
			const bool bOk = Combo->TetherPull();
			UE_LOG(LogLastGod, Log, TEXT("Wickeye %s: PULL pressed on the glowing lens: %s (free %d, tethers %d, was sword %d, attacking %d, stamina %.0f)"), *M->GetName(), bOk ? TEXT("taken") : TEXT("refused"), IsFreeToAttack() ? 1 : 0, HasTethers() ? 1 : 0, bSword ? 1 : 0, Combo->IsAttacking() ? 1 : 0, GetStamina());
			if (bOk) return;
			// (the move refused, the bracket's promise holds: the chain flies to the lens and frees the sight)
			if (ALGEnemy* L = const_cast<ALGEnemy*>(M); HasTethers() && IsFreeToAttack() && FVector::Dist2D(L->GetActorLocation(), GetActorLocation()) < LGCore::PullPick::LensRangeM * 100.f)
			{
				SetActorRotation(FRotator(0.f, (L->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
				if (GetTethers()) GetTethers()->HookLine(1, L, 0.44f);
				L->OnTetherHooked(this);
				return;
			}
		}
	}
	// (LGCore/LGVeyr.h): Veyr's chest hollow, open after a survived howl, takes the press first: the chain flies in
	// and binds him whatever the Tether Pull move could do then (it is still locked in Chapter I)
	if (ALGEnemy::VeyrPhased() && HasTethers() && IsFreeToAttack() && !bNoChain)
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (ALGEnemy* E : Foes->GetAlive())
				if (E && E->GetKind() == ELGFoeKind::Veyr && E->IsExposed() && !E->IsDead() && FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) < 1000.f)
				{
					SetActorRotation(FRotator(0.f, (E->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
					if (GetTethers()) GetTethers()->HookLine(1, E, 0.44f);
					E->OnTetherHooked(this);
					return;
				}
	// his glowing shackle-link takes the press the same way.
	// Tether Pull refused it with the hammer or the sword in hand, inside a blow it could not cancel, short of stamina or
	// past the move's own reach, so a player who pressed HOOK on the glow often got nothing. Within HookReachM (where the
	// button reads HOOK) the chain flies to the link
	if (ALGEnemy::MardunFightOn() && HasTethers() && IsFreeToAttack() && !bNoChain)
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (ALGEnemy* E : Foes->GetAlive())
				if (E && E->GetKind() == ELGFoeKind::Mardun && E->IsExposed() && !E->IsDead() && FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) < LGCore::MardunFight::HookReachM * 100.f)
				{
					const bool bWasAttacking = Combo && Combo->IsAttacking();
					if (Combo) Combo->Interrupt();
					SetActorRotation(FRotator(0.f, (E->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
					if (GetTethers()) GetTethers()->HookLine(1, E, 0.44f);
					UE_LOG(LogLastGod, Log, TEXT("MardunFight: PULL took the glowing link at %.1f m (weapon %d, mid-blow %d)"), FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) / 100.f,
						Combo ? static_cast<int32>(Combo->GetWeapon()) : -1, bWasAttacking ? 1 : 0);
					E->OnTetherHooked(this);
					return;
				}
	// (nobody killed the Thornwarden): its bared tail takes the press the same way, within ThornFight::ReachM
	// (Tether Pull refused it with a weapon in hand, mid-blow or short of stamina); the side it is taken from is the
	// Thornwarden's own rule (OnTetherHooked: its side or back)
	if (HasTethers() && IsFreeToAttack() && !bNoChain)
		if (const ULGAttackTokenSubsystem* Foes = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
			for (ALGEnemy* E : Foes->GetAlive())
				if (E && E->GetKind() == ELGFoeKind::Thornwarden && E->IsExposed() && !E->IsDead() && FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) < LGCore::ThornFight::ReachM * 100.f)
				{
					const bool bWasAttacking = Combo && Combo->IsAttacking();
					if (Combo) Combo->Interrupt();
					SetActorRotation(FRotator(0.f, (E->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
					if (GetTethers()) GetTethers()->HookLine(1, E, 0.44f);
					UE_LOG(LogLastGod, Log, TEXT("ThornFight: PULL on the tail at %.1f m (weapon %d, mid-blow %d)"), FVector::Dist2D(E->GetActorLocation(), GetActorLocation()) / 100.f,
						Combo ? static_cast<int32>(Combo->GetWeapon()) : -1, bWasAttacking ? 1 : 0);
					E->OnTetherHooked(this);
					return;
				}
	// a chest or a burned stone in reach comes first, then the chapter's own E, then Tether Pull
	// (not while the opening's Tether Pull practice is on)
	if (ULGProgressSubsystem* P = bNoUse ? nullptr : GetWorld()->GetSubsystem<ULGProgressSubsystem>())
		if (AActor* Near = P->NearestInteractable(this))
		{
			if (ALGChest* C = Cast<ALGChest>(Near))
			{
				if (IsFreeToAttack() && !Combo->IsAttacking() && IsGrounded()) C->Open(this);
				return;
			}
			// (the move bot's passive dummy is not a threat)
			if (const ALGEnemy* Threat = NearestFoe(900.f); Threat && !Threat->IsDummy())
			{
				P->Toast(TEXT("The stone will not answer while foes are near"), ULGProgressSubsystem::Ember, 2.f);
				LGAudio::Play(this, GetActorLocation(), { TEXT("denied") }, 0.6f, 0.f);
				return;
			}
			if (const APlayerController* PC = Cast<APlayerController>(GetController()))
				if (ALGHUD* Hud = Cast<ALGHUD>(PC->GetHUD())) Hud->OpenMenu();
			return;
		}
	if (ALGGameMode* Mode = bNoUse ? nullptr : GetWorld()->GetAuthGameMode<ALGGameMode>())
		if (Mode->Interact(this)) return;
	SetHolyHands(false);   // (past here the press is the chain's: LGPuzzle's ring, the pull)
	// v0.4: an anchor to swing from or a block to drag, in reach and in front
	if (ALGPuzzleActor* Piece = ALGPuzzleActor::FindUsable(this))
		if (Piece->TryUse(this)) return;
	// Pyre Bind on a broken giant, Hearthbreak / Chainfall on an open foe, else Tether Pull
	// (not while the opening's PULL practice is on: the practice keeps its raider at half health, the grab took
	// him every time and the chain never flew, so the step waited out its timeouts: 6-8 taps, 35-49 s on every gate run)
	if (bNoChain) return;
	if (!bPreferPull && Combo->TryGrab()) return;
	const bool bPulled = Combo->TetherPull();
	if (!bPulled) ALGTetherAnchor::SayWaits(this); // (the press meant the post, and the post waits for the fight)
}

void ALGCharacter::PlayInteract(AActor* Target, float Seconds)
{
	Combo->Interrupt();
	bGuard = false;
	SidestepTime = -1.f;
	GetCharacterMovement()->StopMovementImmediately();
	if (Target) SetActorRotation(FRotator(0.f, (Target->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
	CastLeft = Seconds;
	bCastIsFire = false;   // (a chest opened holds him as a cast does, and is no ember power: the mark stays dark)
	LGAnim::Play(this, TEXT("chest_open"), Seconds);
}

void ALGCharacter::SetMenuOpen(bool bOpen)
{
	bMenuOpen = bOpen;
	MoveInput = FVector2D::ZeroVector;
	bBotMove = false;
	if (bOpen)
	{
		Combo->Interrupt();
		bGuard = bGuardHeld = false;
		GetCharacterMovement()->StopMovementImmediately();
	}
}

FName ALGCharacter::ReactionFor(const FVector& Dir, bool bDeath) const
{
	// Dir runs from the foe to Arin: a blow from his front pushes back along his facing
	const float Rel = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, (-Dir).Rotation().Yaw);
	const TCHAR* Side = FMath::Abs(Rel) <= 50.f ? TEXT("front") : FMath::Abs(Rel) >= 130.f ? TEXT("back") : Rel > 0.f ? TEXT("right") : TEXT("left");
	return FName(*FString::Printf(TEXT("%s_%s"), bDeath ? TEXT("death") : TEXT("hit"), Side));
}

void ALGCharacter::Defeated(const FVector& Dir)
{
	// the mandir's second life: his first death in the chapter after it, and he stands back up (LGMandirRuntime.cpp)
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>(); Mode && Mode->TakeSecondLife())
	{
		Note(TEXT("second_life"));
		LGAnim::Play(this, TEXT("hit"), 0.8f);
		return;
	}
	// (a lost fight is counted here and not in OnArinDefeated: a fall is none)
	LGHelp::Fell(this);
	Note(TEXT("death"));
	Combo->Interrupt();
	bGuard = false;
	GetCharacterMovement()->StopMovementImmediately();
	if (LGAnim::Play(this, ReactionFor(Dir, true), 2.4f) <= 0.f) LGAnim::Play(this, TEXT("hit"), 1.f);
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>()) Mode->OnArinDefeated();
}

void ALGCharacter::DefeatForQA()
{
	if (Health) Health->ApplyDamage(Health->GetHealth() + 1.f);
	Defeated(-GetActorForwardVector());
}

void ALGCharacter::Respawn(const FVector& At, float Yaw)
{
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance()) Anim->StopAllMontages(0.1f);
	// release AIR-15: a Starfall into a chasm never landed; its slam fired on the first touchdown after the respawn
	Combo->Interrupt();
	// (whoever held him as he fell holds him no more: held for good he could not move, and hung in the air. Nobody takes hold
	// of him between a retry's beginning and here: every grab is made in a foe's own tick)
	if (bSeized) GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	bSeized = false;
	bJumpBuffered = bGlideArmed = bGliding = bAirPose = bAirAttackUsed = false;
	Jumps = 0;
	PendingDodgeAt = PendingSideAt = PendingGuardAt = -9.0;
	const ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>();
	Health->ResetHealth(P ? P->MaxHealth() : -1.f);
	Stamina = 100.f;
	DodgeLeft = StaggerLeft = CastLeft = RoarLeft = LandingLeft = Takeoff = ZipLeft = 0.f;
	HammerBuffer.Clear(); // (a press from before the respawn is not his first act after it)
	SidestepTime = -1.f;
	KnockVel = FVector::ZeroVector;
	bGuard = bHardLanding = false;
	SetMenuOpen(false);
	// (the fall death ends here; his air control back, the fall and the hole he fell into forgotten)
	if (FallDeathT >= 0.f || bFallDefeatSent) { if (FallAirControl > 0.f) GetCharacterMovement()->AirControl = FallAirControl; }
	FallDeathT = -1.f;
	bFallDefeatSent = false;
	VoidTime = TrappedTime = 0.f;
	bFallTrap = bInPit = false;
	PitStuckTime = PitPushTime = 0.f;
	PeakZ = FallTopZ = static_cast<float>(At.Z);
	{
		const FRotator Face(0.f, Yaw, 0.f);
		LGSolid::Place(this, At, &Face, 240.f);
	}
	if (AController* C = GetController()) C->SetControlRotation(FRotator(-6.f, Yaw, 0.f));
	GetCharacterMovement()->StopMovementImmediately();
	Immune = 1.5f;
	AwaitGround();
	Note(TEXT("respawn"));
}

// ---------------- QA ----------------
void ALGCharacter::ResetForQA()
{
	bShiftDown = false; // first, or releasing Shift would roll
	for (const TCHAR* A : { TEXT("IA_Light"), TEXT("IA_Heavy"), TEXT("IA_Jump"), TEXT("IA_Guard"), TEXT("IA_Shift") }) OnAction(A, false);
	bSprintHeld = bWalkHeld = false;
	BotMove(FVector2D::ZeroVector);
	Combo->Interrupt();
	Combo->ResetQA();
	Health->ResetHealth();
	Stamina = 100.f;
	DodgeLeft = Immune = StaggerLeft = CastLeft = FireCooldown = RoarLeft = LandingLeft = Takeoff = ZipLeft = 0.f;
	HammerBuffer.Clear();
	SidestepTime = -1.f;
	bHardLanding = bGuard = bGuardHeld = bJumpBuffered = bGlideArmed = bGliding = false;
	KnockVel = FVector::ZeroVector;
	ParryUntil = LastGuardPress = -9.0;
	for (double& T : LastTap) T = -9.0;
	if (LockTarget.IsValid()) ToggleLock();
	GetCharacterMovement()->StopMovementImmediately();
	ActionCounts.Reset();
	LastApex = LastDoubleGain = GlideSeconds = GlideFallSpeed = 0.f;
}

void ALGCharacter::StepOffLedge(float HeightCm)
{
	AddActorWorldOffset(FVector(0.f, 0.f, HeightCm), false, nullptr, ETeleportType::TeleportPhysics);
	bLeftByJump = false;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
}

// ---------------- tick ----------------
static TAutoConsoleVariable<int32> CVarGroundGuard(TEXT("lg.GroundGuard"), 1, TEXT("Round 24: hold Arin until there is ground, lift him out of buried ground, bring him back from a fall through the world (0 off)"));
static TAutoConsoleVariable<int32> CVarSolidPushOut(TEXT("lg.SolidPushOut"), 1, TEXT("1.0.39: a body overlapping the closed collision of a rock, a wall or a hut is moved out of it (0 off)"));
static TAutoConsoleVariable<int32> CVarSmallSteps(TEXT("lg.SmallSteps"), 1, TEXT("Round 24: movement steps of at most 25 ms (0: the old 50 ms)"));

void ALGCharacter::TickGroundGuard(float Dt)
{
	if (CVarGroundGuard.GetValueOnGameThread() == 0) { bAwaitGround = false; return; }
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Move || !Cap) return;
	const float Half = Cap->GetScaledCapsuleHalfHeight();
	const FVector P = GetActorLocation();
	// (the shapes his own movement meets, not the drawn triangles: a tree collides by a hull round its trunk, and a
	// complex trace found its crown's branches over his feet when he leapt into it and lifted him onto them, again and again)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGGroundGuard), false, this);
	auto GroundAt = [&](const FVector& From, float Down, FHitResult& Hit)
	{
		return GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, Down), ECC_Pawn, Q) && Hit.ImpactNormal.Z > 0.5f && !Cast<APawn>(Hit.GetActor());
	};
	// 1. held still until the ground under him exists (a level still streaming in, a spawn traced before its terrain
	// had collision); then set on it. At most 8 s, then he is let go as before
	if (bAwaitGround)
	{
		AwaitTime += Dt;
		FHitResult Hit;
		// (from 3 m over him first, so a cave's roof is not taken for his floor; then from 200 m up, for a spawn left under
		// the terrain by a trace that found nothing)
		// (and never from over a roof he stands under, LGCore::Pit::GroundFrom: the mandir's porch roof, 4.05 m
		// over its floor, was under the 3 m start and he came back from a death standing on it)
		FHitResult Above;
		const bool bAbove = GetWorld()->LineTraceSingleByChannel(Above, P + FVector(0.f, 0.f, Half), P + FVector(0.f, 0.f, Half + LGCore::Pit::GroundFromUp * 100.f), ECC_Pawn, Q) && !Cast<APawn>(Above.GetActor());
		const float FromUp = LGCore::Pit::GroundFrom(bAbove, bAbove ? static_cast<float>(Above.ImpactPoint.Z - P.Z - Half) / 100.f : 0.f) * 100.f;
		if (bAbove && AwaitTime <= Dt) UE_LOG(LogLastGod, Log, TEXT("Ground guard: a roof %.2f m over his head at %s, the ground looked for from under it"), (Above.ImpactPoint.Z - P.Z - Half) / 100.f, *P.ToCompactString());
		if (GroundAt(P + FVector(0.f, 0.f, Half + FromUp), 30000.f, Hit) || GroundAt(P + FVector(0.f, 0.f, 20000.f), 40000.f, Hit) || AwaitTime > 8.f)
		{
			if (Hit.bBlockingHit && P.Z - Half < Hit.ImpactPoint.Z - 2.f) LGSolid::Place(this, FVector(P.X, P.Y, Hit.ImpactPoint.Z + Half + 2.f), nullptr, 150.f, bHasSafe ? &LastSafe : nullptr);
			if (Move->MovementMode == MOVE_None) Move->SetMovementMode(MOVE_Falling);
			bAwaitGround = false;
			if (AwaitTime > 0.1f) UE_LOG(LogLastGod, Log, TEXT("Ground guard: ground found after %.2f s"), AwaitTime);
		}
		else
		{
			if (Move->MovementMode != MOVE_None) { Move->StopMovementImmediately(); Move->DisableMovement(); ++GroundWaits; }
			return;
		}
	}
	if (bCinematic || ZipLeft > 0.f || Move->MovementMode == MOVE_None || Move->MovementMode == MOVE_Flying || Move->MovementMode == MOVE_Custom) { SunkTime = 0.f; LostTime = 0.f; return; }
	// 2. the last ground he stood on, a quarter second apart (never a pit's floor, LGCore/LGPit)
	TickPit(Dt, Half, P);
	TickFallJudge(Dt, Half, P);
	if (IsFallDying()) { SunkTime = LostTime = 0.f; return; }
	if ((SafeTimer -= Dt) <= 0.f && !bInPit && !bFallTrap && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor())
	{
		SafeTimer = 0.25f;
		LastSafe = P;
		bHasSafe = true;
	}
	// 3. buried: an upward-facing surface between his head and 35 cm over his feet (the terrain's face above his boots)
	FHitResult In;
	// (only what blocks a body like his: a river's surface or a trigger is no floor; never a foe's capsule)
	const bool bSunk = GetWorld()->LineTraceSingleByChannel(In, P + FVector(0.f, 0.f, Half * 0.85f), P - FVector(0.f, 0.f, Half - 35.f), ECC_Pawn, Q)
		&& In.ImpactNormal.Z > 0.6f && !In.bStartPenetrating && !Cast<APawn>(In.GetActor());
	SunkTime = bSunk ? SunkTime + Dt : 0.f;
	if (bSunk && LGCore::ShouldLift(P.Z - Half, In.ImpactPoint.Z, SunkTime))
	{
		LGSolid::Place(this, FVector(P.X, P.Y, In.ImpactPoint.Z + Half + 2.f), nullptr, 150.f, bHasSafe ? &LastSafe : nullptr);
		Move->Velocity.Z = 0.f;
		Move->SetMovementMode(MOVE_Falling);
		SunkTime = 0.f;
		++Unsinks;
		Note(TEXT("unsink"));
		UE_LOG(LogLastGod, Log, TEXT("Ground guard: Arin was %.0f cm inside the ground at %s, lifted"), In.ImpactPoint.Z - (P.Z - Half), *P.ToCompactString());
		return;
	}
	// 4. falling with no ground anywhere under him for 2.5 s (through the terrain, off the world): back to the last ground
	FHitResult Below;
	const bool bLost = Move->IsFalling() && Move->Velocity.Z < -200.f && !bGliding && !GroundAt(P, 50000.f, Below);
	LostTime = bLost ? LostTime + Dt : 0.f;
	// (in play a fall with no ground under him is his death, TickFallJudge; this rescue is the bots' and QA's)
	if (LostTime > LGCore::LostSeconds && !UsesFallRescue()) { LostTime = 0.f; BeginFallDeath(TEXT("chasm")); return; }
	if (LostTime > LGCore::LostSeconds && bHasSafe)
	{
		LGSolid::Place(this, LastSafe + FVector(0.f, 0.f, 20.f));
		Move->StopMovementImmediately();
		LostTime = 0.f;
		++Rescues;
		Note(TEXT("rescue"));
		UE_LOG(LogLastGod, Log, TEXT("Ground guard: Arin fell with no ground under him, back at %s"), *LastSafe.ToCompactString());
	}
}

// eight probes 3 m round him say whether he stands in
// a pit (LGCore::Pit::InPit); there a push that goes nowhere for 0.4 s hops him over the lowest rim, and 3 s of pushing
// with under a metre made puts him back on the rim, no health taken
void ALGCharacter::TickPit(float Dt, float Half, const FVector& P)
{
	namespace Pit = LGCore::Pit;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// (the fill eases in over half a second in a pit and out as he leaves; off and hidden on open ground)
	// (a fall: the highest point since he left the ground; landing over 4 m under it and under the ground he left, that
	// ground stays his way back)
	if (Move->IsFalling()) FallTopZ = FMath::Max(FallTopZ, P.Z);
	else
	{
		if (!bFallTrap && bHasSafe && FallTopZ - P.Z > Pit::FallTrapDrop * 100.f && LastSafe.Z - P.Z > Pit::FallTrapDrop * 100.f && !bCinematic)
		{
			bFallTrap = true;
			FallSafe = LastSafe;
			FallTrapTime = 0.f;
			PitFrom = P;
			PitStuckTime = 0.f;
			UE_LOG(LogLastGod, Log, TEXT("Pit: Arin fell %.1f m, the way back is %s"), (FallTopZ - P.Z) / 100.f, *FallSafe.ToCompactString());
		}
		FallTopZ = P.Z;
	}
	if (bFallTrap && Move->IsMovingOnGround() && ((FallTrapTime += Dt) > Pit::FallTrapForget || P.Z >= FallSafe.Z - Pit::PitRise * 100.f - 70.f))
		bFallTrap = false;
	PitGlow = FMath::FInterpConstantTo(PitGlow, (bInPit || bFallTrap) ? 1.f : 0.f, Dt, 2.f);
	if (PitFill)
	{
		PitFill->SetVisibility(PitGlow > 0.01f);
		if (PitGlow > 0.01f) PitFill->SetIntensity(PitGlow * 220.f);
	}
	if (!Move->IsMovingOnGround()) { PitPushTime = 0.f; return; }
	if ((PitTimer -= Dt) <= 0.f)
	{
		PitTimer = 0.25f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGPitProbe), false, this);
		const float Feet = P.Z - Half;
		for (int32 I = 0; I < Pit::PitProbes; ++I)
		{
			const float A = I * 2.f * PI / Pit::PitProbes;
			const FVector At = P + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * (Pit::PitProbeRadius * 100.f);
			FHitResult Hit;
			// the ground under a body standing on the probe, not "no ground" (LGCore::Pit::ProbeRead). Each body met is
			// left out and the trace made again
			FCollisionQueryParams Under = Q;
			Pit::EProbe Read = Pit::EProbe::Again;
			for (int32 Pass = 0; Read == Pit::EProbe::Again; ++Pass)
			{
				const bool bMet = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, Pit::PitProbeUp * 100.f), At - FVector(0.f, 0.f, 3000.f), ECC_Pawn, Under);
				Read = Pit::ProbeRead(bMet, bMet && Cast<APawn>(Hit.GetActor()) != nullptr, Pass);
				if (Read == Pit::EProbe::Again) Under.AddIgnoredActor(Hit.GetActor());
			}
			PitRise[I] = Read == Pit::EProbe::Ground ? (Hit.ImpactPoint.Z - Feet) / 100.f : -100.f;
		}
		const bool bWas = bInPit;
		bInPit = Pit::InPit(PitRise);
		// a roof over his head inside the probes' reach is a room, not a hole (LGCore::Pit::Roofed). Under the
		// mandir's porch and hall roofs every probe read the roof's top as a rim over him
		if (bInPit)
		{
			FHitResult Roof;
			const bool bAbove = GetWorld()->LineTraceSingleByChannel(Roof, P + FVector(0.f, 0.f, Half), P + FVector(0.f, 0.f, Pit::PitProbeUp * 100.f), ECC_Pawn, Q) && !Cast<APawn>(Roof.GetActor());
			const float AboveM = bAbove ? static_cast<float>(Roof.ImpactPoint.Z - P.Z) / 100.f : 0.f;
			if (Pit::Roofed(bAbove, AboveM))
			{
				bInPit = false;
				if (!bPitRoofed) UE_LOG(LogLastGod, Log, TEXT("Pit: a roof %.1f m over Arin at %s: a room, not a pit"), AboveM, *P.ToCompactString());
				bPitRoofed = true;
			}
			else bPitRoofed = false;
		}
		else bPitRoofed = false;
		if (bInPit && !bWas) { PitFrom = P; PitStuckTime = 0.f; UE_LOG(LogLastGod, Log, TEXT("Pit: Arin in a pit at %s"), *P.ToCompactString()); }
		// (telegraphed): a drop that would kill him (LGCore::Fall::LethalDropM, or no ground) within the probes' 3 m,
		// inside the play area, is said once for each stretch of edge 60 m apart, four times in a map at most
		if (!UsesFallRescue() && EdgeWarns < 4)
		{
			const ALGPlayBounds* B = ALGPlayBounds::Get(GetWorld());
			for (int32 I = 0; I < Pit::PitProbes; ++I)
			{
				if (PitRise[I] > -LGCore::Fall::LethalDropM) continue;
				const float A = I * 2.f * PI / Pit::PitProbes;
				const FVector At = P + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * (Pit::PitProbeRadius * 100.f);
				if (B && B->HasArea() && B->OutsideBy(At) > 0.f) continue;
				if (EdgeWarnedAt.ContainsByPredicate([&At](const FVector& W) { return FVector::Dist2D(W, At) < 6000.f; })) break;
				EdgeWarnedAt.Add(At);
				++EdgeWarns;
				Note(TEXT("edge_warn"));
				if (ULGProgressSubsystem* Prog = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) Prog->Toast(TEXT("Careful: a fall from here is deadly"), ULGProgressSubsystem::Amber, 3.f);
				UE_LOG(LogLastGod, Log, TEXT("Fall: a deadly drop beside Arin at %s, said"), *At.ToCompactString());
				break;
			}
		}
	}
	const bool bPushing = Move->GetCurrentAcceleration().SizeSquared2D() > 1.f;
	// (also out of a pit by the probes' count: pushing 3 s with under a metre made while a metre or more below the last
	// safe ground is the same trap, a hole the eight probes read as open)
	const bool bLow = bHasSafe && LastSafe.Z - P.Z > 100.f;
	if ((!bInPit && !bLow && !bFallTrap) || bCinematic) { PitPushTime = PitStuckTime = 0.f; return; }
	// (pushing into a foe is a fight, not a trap)
	if (!bInPit && IsInCombat(800.f)) { PitStuckTime = 0.f; return; }
	if (!bPushing) { PitPushTime = 0.f; return; }
	if (!bInPit && PitStuckTime <= 0.f) PitFrom = P;
	PitStuckTime += Dt;
	PitPushTime = Move->Velocity.Size2D() < 120.f ? PitPushTime + Dt : 0.f;
	const int32 Rim = Pit::LowestRim(PitRise);
	if (bInPit && PitPushTime >= Pit::PitHopAfter && Rim >= 0 && Pit::CanHop(PitRise[Rim]))
	{
		const float A = Rim * 2.f * PI / Pit::PitProbes;
		LaunchCharacter(FVector(FMath::Cos(A) * 380.f, FMath::Sin(A) * 380.f, Pit::HopUpSpeed(PitRise[Rim], Move->GravityScale)), true, true);
		PitPushTime = 0.f;
		++PitHops;
		Note(TEXT("pit_hop"));
		UE_LOG(LogLastGod, Log, TEXT("Pit: Arin hops out over a %.1f m rim"), PitRise[Rim]);
		return;
	}
	// (the stuck window slides: 3 s of pushing that made a metre or more starts the count again from here)
	if (PitStuckTime >= Pit::PitStuckSeconds && FVector::Dist2D(P, PitFrom) >= Pit::PitStuckProgress * 100.f) { PitStuckTime = 0.f; PitFrom = P; }
	// (In play there is no lift back to the rim: pushing for LGCore::Fall::TrappedS with no headway in a pit or a hole
	// he fell into, no hop clearing it, is his death and the respawn by the rim. The lift stays for the bots and QA,
	// UsesFallRescue)
	if (!UsesFallRescue())
	{
		if ((bInPit || bFallTrap) && PitStuckTime >= LGCore::Fall::TrappedS && FVector::Dist2D(P, PitFrom) < Pit::PitStuckProgress * 100.f)
		{
			PitStuckTime = PitPushTime = 0.f;
			BeginFallDeath(TEXT("trapped"));
		}
		return;
	}
	if (bHasSafe && Pit::Stuck(PitStuckTime, static_cast<float>(FVector::Dist2D(P, PitFrom)) / 100.f))
	{
		LGSolid::Place(this, (bFallTrap ? FallSafe : LastSafe) + FVector(0.f, 0.f, 20.f), nullptr, 150.f, &LastSafe);
		bFallTrap = false;
		Move->StopMovementImmediately();
		bInPit = false;
		PitStuckTime = PitPushTime = 0.f;
		PitTimer = 0.5f;
		++PitOuts;
		Note(TEXT("pit_out"));
		UE_LOG(LogLastGod, Log, TEXT("Pit: Arin stuck 3 s, back on the rim at %s"), *LastSafe.ToCompactString());
	}
}

void ALGCharacter::SetNightRim(bool bOn)
{
	// (A/B: a NoRim.on file in Saved turns it off, to measure it against the night arena's frame rate)
	static const bool bNoRim = FPaths::FileExists(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("NoRim.on")));
	if (ArinRim) ArinRim->SetVisibility(bOn && !bNoRim);
}

// lg.ArinHeadTrue 0 leaves the v7 head as wide as the body's scale draws it (4.7% wider for its height than modelled)
static TAutoConsoleVariable<int32> CVarArinHeadTrue(TEXT("lg.ArinHeadTrue"), 1, TEXT("The v7 head keeps its modelled proportions on Arin's scaled body: a counter-scale on the head bone, eased down the neck (0 = off)"));

void ALGCharacter::SetSkinLevelLight(float V)
{
	SkinLevelLight = FMath::Clamp(V, 0.f, 1.25f);
	// (only the materials that have the value: the v7 head's and the body's skin under it; nothing else gets an instance)
	TArray<USkeletalMeshComponent*> Meshes;
	GetComponents<USkeletalMeshComponent>(Meshes);
	static const FName Name(TEXT("LevelLight"));
	for (USkeletalMeshComponent* M : Meshes)
		for (int32 I = 0; M && I < M->GetNumMaterials(); ++I)
		{
			UMaterialInterface* Mat = M->GetMaterial(I);
			float Was = 0.f;
			if (!Mat || !Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Was)) continue;
			if (UMaterialInstanceDynamic* D = M->CreateAndSetMaterialInstanceDynamic(I)) D->SetScalarParameterValue(Name, SkinLevelLight);
		}
}

// (v7x): the mark's glow, every frame. What lights it, and where each of those is read from:
//   the line that names it    the chapter director's current line, by its voice id (attack_02: "(line) ")
//   a shrine's ember          a static mesh that wears /Game/Materials/M_Ember (the ember sphere on a shrine), within
//                             4.5 m of him; the level's are looked up again every 5 s
//   an ember power, a brand's ember move
//                             FIRE's cast (CastLeft, when it is FIRE's and not a chest's), Ash Fury's roar (RoarLeft), and the move under way
//                             when it is bought with fire (Cinder Maelstrom, Rift Brand, Pyreshard) or named for the
//                             ember (Ember Cyclone, Ember Spike)
// (rc/1.0.39): the painted outfit, behind lg.ArinOutfit: on by default  (judged in the game: the chest reads clean and the figure matches the painted head; 0 is the way back). Scripts/import_arin_outfit.py
// makes /Game/Characters/Outfit: copies of the body's slot materials with the asset side's paint (tint 1), the v7 head's
// skin with its neck strip on the painted skin, and the rebuilt mantle (SKM_ArinMantle, on SKM_Arin's skeleton), which
// takes the Fur slot's place. Only Arin's own components are changed: the father wears SKM_Arin with the V02 materials.
// The ember patches carry no glow here (their emissive map is the old crack pattern, not the painted one)
static TAutoConsoleVariable<int32> CVarArinOutfit(TEXT("lg.ArinOutfit"), 1, TEXT("Arin's outfit: 1 = the painted outfit and the rebuilt mantle (/Game/Characters/Outfit, the default), 0 = the body's own materials and fur. Read when he is spawned; -devArinOutfit=<n> on the command line"));

static TAutoConsoleVariable<int32> CVarArinOutfitSkin(TEXT("lg.ArinOutfitSkin"), 0, TEXT("With lg.ArinOutfit 1: 1 = the painted skin and ember patches too, 0 = his v7 skin (the default: the projected skin paint is dark where a strap or the bracer hid the skin)"));

int32 LG::ArinOutfit()
{
	static int32 FromCmd = -1;
	static bool bRead = false;
	if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devArinOutfit="), FromCmd); }
	return FromCmd >= 0 ? FromCmd : CVarArinOutfit.GetValueOnGameThread();
}

void ALGCharacter::ApplyOutfit()
{
	if (LG::ArinOutfit() != 1 || !GetMesh()) return;
	const TCHAR* Dir = TEXT("/Game/Characters/Outfit/");
	auto Mat = [Dir](const TCHAR* Name) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	USkeletalMesh* MantleMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Outfit/SKM_ArinMantle.SKM_ArinMantle"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* SkinM = Mat(TEXT("MI_ArinOutfit_SkinNoHead"));
	if (!MantleMesh || !SkinM) { UE_LOG(LogLastGod, Warning, TEXT("Outfit: assets missing, the body keeps its own")); return; }
	USkeletalMeshComponent* Body = GetMesh();
	int32 Set = 0;
	// (his skin stays the v7 head's own, the body's v7 skin and patches: the projected skin paint had dark and grey
	// strokes where the projection saw a strap, the bracer or the pelt's shade instead of skin, drawn as a black strip above
	// his bracers in the game. lg.ArinOutfitSkin 1 puts the painted skin back for a later, repainted version)
	const bool bPaintedSkin = CVarArinOutfitSkin.GetValueOnGameThread() != 0;
	for (const TCHAR* Slot : { TEXT("Cloth"), TEXT("Leather"), TEXT("Metal"), TEXT("Ember") })
	{
		if (!bPaintedSkin && FCString::Strcmp(Slot, TEXT("Ember")) == 0) continue;
		if (UMaterialInterface* M = Mat(*FString::Printf(TEXT("MI_ArinOutfit_%s"), Slot)); M && Body->GetMaterialIndex(Slot) != INDEX_NONE) { Body->SetMaterialByName(Slot, M); ++Set; }
	}
	if (bPaintedSkin) Body->SetMaterialByName(TEXT("Skin"), SkinM);
	LG::ShowSlots(Body, { TEXT("Fur") }, false);
	// (the head's neck strip samples the body's skin: the painted one now)
	if (UMaterialInterface* FaceSkin = bPaintedSkin ? Mat(TEXT("MI_ArinOutfit_FaceSkin")) : nullptr)
		for (UActorComponent* AC : GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace")))
			if (USkeletalMeshComponent* F = Cast<USkeletalMeshComponent>(AC); F && F->GetMaterialIndex(TEXT("M_Arin_FaceSkin")) != INDEX_NONE) F->SetMaterialByName(TEXT("M_Arin_FaceSkin"), FaceSkin);
	USkeletalMeshComponent* Mantle = NewObject<USkeletalMeshComponent>(this, TEXT("ArinMantle"));
	Mantle->SetSkeletalMeshAsset(MantleMesh);
	Mantle->SetupAttachment(Body);
	Mantle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mantle->SetCastShadow(Body->CastShadow);
	Mantle->LightingChannels = Body->LightingChannels;
	Mantle->bUseAttachParentBound = true;
	Mantle->SetLeaderPoseComponent(Body);
	// (the pelt's own material on every slot, whatever the imported mesh carries)
	if (UMaterialInterface* Pelt = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Outfit/M_ArinMantle.M_ArinMantle"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		for (int32 I = 0; I < Mantle->GetNumMaterials(); ++I) Mantle->SetMaterial(I, Pelt);
	Mantle->RegisterComponent();
	UE_LOG(LogLastGod, Log, TEXT("Outfit: painted, %d slots, %s skin, mantle on (fur hidden)"), Set, bPaintedSkin ? TEXT("painted") : TEXT("v7"));
}

//   badly hurt                his health component's share, under 0.3
void ALGCharacter::TickMark(float Dt)
{
	if (!bV7Head) return;
	LGCore::Mark::In In;
	MarkWhy.Reset();
	const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr;
	const ALGChapterDirector* Dir = Mode ? Mode->GetDirector() : nullptr;
	if (const FLGLine* L = Dir ? Dir->CurrentLine() : nullptr)
		In.bStoryLine = L->Voice == TEXT("attack_02") || L->Text.Contains(TEXT("mark in the shrine"));
	In.bForge = Dir && Dir->InForge() && LGCore::Forge::SignAt(Dir->GetSceneTime()) > 0.0;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - MarkShrinesAt > 5.0)
	{
		MarkShrinesAt = Now;
		MarkShrines.Reset();
		static const FSoftObjectPath EmberPath(TEXT("/Game/Materials/M_Ember.M_Ember"));
		if (UMaterialInterface* Ember = Cast<UMaterialInterface>(EmberPath.ResolveObject()))
			for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			{
				UStaticMeshComponent* C = It->GetStaticMeshComponent();
				UMaterialInterface* M0 = C && C->GetNumMaterials() == 1 ? C->GetMaterial(0) : nullptr;
				if (M0 && (M0 == Ember || M0->GetBaseMaterial() == Ember->GetBaseMaterial())) MarkShrines.Add(It->GetActorLocation());
			}
	}
	for (const FVector& At : MarkShrines)
		if (FVector::Dist2D(At, GetActorLocation()) < 450.f && FMath::Abs(At.Z - GetActorLocation().Z) < 400.f) { In.bAtShrine = true; break; }
	const LGCore::MoveSpec* Move = Combo ? Combo->GetCurrentMove() : nullptr;
	const bool bMove = Move && LGCore::Mark::EmberMove(Move->Name, Move->Unlock);
	const bool bFire = CastLeft > 0.f && bCastIsFire;
	In.bEmber = bFire || RoarLeft > 0.f || bMove;
	In.Health01 = Health ? Health->GetFraction() : 1.f;
	In.bAlive = Health && !Health->IsDead();
	static const LGCore::Mark::Params P;
	float V = static_cast<float>(LGCore::Mark::Step(MarkState, In, P, Dt));
	if (In.bStoryLine) MarkWhy += TEXT("line ");
	if (In.bForge) MarkWhy += TEXT("forge ");
	if (In.bAtShrine) MarkWhy += TEXT("shrine ");
	if (In.bEmber) MarkWhy += bFire ? TEXT("fire ") : RoarLeft > 0.f ? TEXT("roar ") : TEXT("ember_move ");
	if (In.bAlive && In.Health01 < P.LowHealth) MarkWhy += TEXT("hurt ");
	if (MarkGlowForce >= 0.f) { V = FMath::Clamp(MarkGlowForce, 0.f, 1.f); MarkWhy += TEXT("qa "); }
	MarkGlowShown = V;
	// (sent while it changes, which is a few frames at a time, and once a second besides: a head put on since the last
	// change starts from its material's own 0, and a head without the value is not asked every frame)
	const bool bChanged = FMath::Abs(V - MarkGlowSent) >= 0.004f || (V <= 0.f && MarkGlowSent > 0.f);
	if (Now - MarkSentAt < (bChanged && MarkGlowSent >= 0.f ? 0.0 : 1.0)) return;
	MarkSentAt = Now;
	// (only the head's materials that have the value: nothing else gets an instance)
	static const FName Name(TEXT("MarkGlow"));
	bool bSent = false;
	for (UActorComponent* AC : GetComponentsByTag(USkeletalMeshComponent::StaticClass(), TEXT("MetaFace")))
		if (USkeletalMeshComponent* M = Cast<USkeletalMeshComponent>(AC))
			for (int32 I = 0; I < M->GetNumMaterials(); ++I)
			{
				UMaterialInterface* Mat = M->GetMaterial(I);
				float Was = 0.f;
				if (!Mat || !Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Was)) continue;
				if (UMaterialInstanceDynamic* D = M->CreateAndSetMaterialInstanceDynamic(I)) { D->SetScalarParameterValue(Name, V); bSent = true; }
			}
	if (bSent) MarkGlowSent = V;
}

void ALGCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickMark(DeltaSeconds);
	TickSkipHold();
	if (bV7Head)
		if (ULGAnimInstance* Body = GetMesh() ? Cast<ULGAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr)
		{
			const FVector S = GetMesh()->GetRelativeScale3D();
			Body->HeadWide = CVarArinHeadTrue.GetValueOnGameThread() != 0 && S.X > KINDA_SMALL_NUMBER ? static_cast<float>(S.Z / S.X) : 1.f;
		}
	TickFallDeath(DeltaSeconds);
	TickGroundGuard(DeltaSeconds);
	TickFreeLook();
	TickHammer(DeltaSeconds);
	// (the rim 1.6 m beyond Arin from the lens and 2.1 m up)
	if (ArinRim && ArinRim->IsVisible())
		if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
			ArinRim->SetWorldLocation(GetActorLocation() + (GetActorLocation() - PC->PlayerCameraManager->GetCameraLocation()).GetSafeNormal2D() * 160.f + FVector(0.f, 0.f, 210.f));
	if (CVarSmallSteps.GetValueOnGameThread() == 0) { GetCharacterMovement()->MaxSimulationTimeStep = 0.05f; GetCharacterMovement()->MaxSimulationIterations = 8; }
	if (FLGArmQA::IsOn())
	{
		if (!ArmQA) ArmQA = MakeUnique<FLGArmQA>();
		ArmQA->Tick(this, DeltaSeconds);
	}
#if !UE_BUILD_SHIPPING
	// QA: every pit in the chapter, Arin walked into each (LGPitScan.cpp, Tools/pit_gate.py)
	if (FLGPitScan::IsOn())
	{
		static TUniquePtr<FLGPitScan> PitScan;
		if (!PitScan) PitScan = MakeUnique<FLGPitScan>();
		PitScan->Tick(this, DeltaSeconds);
	}
#endif
	// a heartbeat under 30 % health, and a dry knock when stamina runs out
	if (Health && !Health->IsDead() && !bCinematic && Health->GetFraction() < 0.3f)
	{
		if ((HeartLeft -= DeltaSeconds) <= 0.f) { HeartLeft = 1.1f; LGAudio::Event(this, TEXT("ui.heartbeat"), GetActorLocation(), 1.f, TEXT("under 30 %")); }
	}
	else HeartLeft = 0.f;
	if (Stamina <= 0.f && StaminaWas > 0.f) LGAudio::Event(this, TEXT("ui.stamina_empty"), GetActorLocation(), 1.f);
	StaminaWas = Stamina;
	// the camera guard rides the player's camera manager (LGCameraGuard.h)
	if (!bGuardInstalled)
		if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
		{
			ULGCameraGuard::Install(PC);
			bGuardInstalled = true;
		}
#if !UE_BUILD_SHIPPING
	// QA (-devLightProbe): every 6 s, what lights Arin: each visible light that reaches him, the post-process volumes and his body's materials (Chapter III's red-orange skin)
	static const bool bLightProbe = FParse::Param(LGLaunch::Line(), TEXT("devLightProbe"));
	if (bLightProbe && IsPlayerControlled() && (LightProbeClock -= DeltaSeconds) <= 0.f)
	{
		LightProbeClock = 6.f;
		const FVector At = GetActorLocation();
		for (TObjectIterator<ULightComponent> It; It; ++It)
		{
			ULightComponent* L = *It;
			if (!L || L->GetWorld() != GetWorld() || !L->IsVisible() || L->Intensity <= 0.f || !L->IsRegistered()) continue;
			const ULocalLightComponent* LL = Cast<ULocalLightComponent>(L);
			const float D = LL ? static_cast<float>(FVector::Dist(LL->GetComponentLocation(), At)) : 0.f;
			if (LL && D > LL->AttenuationRadius) continue;
			const FLinearColor C = L->GetLightColor();
			UE_LOG(LogLastGod, Log, TEXT("LightProbe t=%.1f %s %s/%s: colour (%.2f, %.2f, %.2f) intensity %.2f, %.0f cm off (radius %.0f), channels %d%d%d, temp %d %.0f"), GetWorld()->GetTimeSeconds(), *L->GetClass()->GetName(), *GetNameSafe(L->GetOwner()), *L->GetName(),
				C.R, C.G, C.B, L->Intensity, D, LL ? LL->AttenuationRadius : 0.f, L->LightingChannels.bChannel0, L->LightingChannels.bChannel1, L->LightingChannels.bChannel2, L->bUseTemperature, L->Temperature);
		}
		for (int32 I = 0; I < GetMesh()->GetNumMaterials(); ++I)
			UE_LOG(LogLastGod, Log, TEXT("LightProbe body material %d: %s"), I, *GetPathNameSafe(GetMesh()->GetMaterial(I)));
		if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
		{
			const FMinimalViewInfo& V = PC->PlayerCameraManager->GetCameraCacheView();
			const FPostProcessSettings& P = V.PostProcessSettings;
			UE_LOG(LogLastGod, Log, TEXT("LightProbe view pp weight %.2f: WhiteTemp %d %.0f, ColorGain %d (%.2f %.2f %.2f), Saturation %d (%.2f %.2f %.2f)"), V.PostProcessBlendWeight, P.bOverride_WhiteTemp, P.WhiteTemp,
				P.bOverride_ColorGain, P.ColorGain.X, P.ColorGain.Y, P.ColorGain.Z, P.bOverride_ColorSaturation, P.ColorSaturation.X, P.ColorSaturation.Y, P.ColorSaturation.Z);
		}
	}
#endif
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	if (Dt <= 0.f || Health->IsDead()) return;
	for (float* T : { &Immune, &CastLeft, &FireCooldown, &StaggerLeft, &RoarLeft, &LandingLeft }) *T = FMath::Max(0.f, *T - Dt);
	if (bSeized) StaggerLeft = FMath::Max(StaggerLeft, 0.1f); // held by a boss's grab: no control until slammed down
	if (LandingLeft <= 0.f) bHardLanding = false;
	const LGCore::MoveSpec* M = Combo->GetCurrentMove();
	// stamina: 24/s free, 4/s attacking, 10/s rolling, none while gliding or guarding; x1.5 in Ash Fury
	const float Regen = (M || CastLeft > 0.f) ? 4.f : DodgeLeft > 0.f ? 10.f : (bGliding || bGuard) ? 0.f : 24.f;
	Stamina = FMath::Clamp(Stamina + Dt * Regen * (Combo->IsFuryActive() ? 1.5f : 1.f), 0.f, 100.f);
	// the guard is up while Q is held and Arin is otherwise free on the ground
	const bool bWasGuarding = bGuard;
	bGuard = bGuardHeld && IsGrounded() && !M && DodgeLeft <= 0.f && SidestepTime < 0.f && StaggerLeft <= 0.f && RoarLeft <= 0.f && CastLeft <= 0.f;
	if (bGuard && !bWasGuarding) Note(TEXT("guard"));
	GuardTime = bGuard ? GuardTime + Dt : 0.f;
	// (blade spec v2, 4): the guard is "Brands High", an upper-body pose on the idle stance (ULGAnimInstance's carry
	// IK, set by ULGTetherComponent), so the block clip's wide crouch is not played
	const bool bR8Guard = LGUE3::R8On() && HasTethers();
	if (bGuard && !bR8Guard && !LGAnim::IsPlaying(this, TEXT("guard"))) LGAnim::Play(this, TEXT("guard"), 0.9f);
	if (bR8Guard && LGAnim::IsPlaying(this, TEXT("guard"))) LGAnim::Stop(this, TEXT("guard"));
	// the guard holds its block (the clip's raised pose, 0.2-0.66 s): played through, its 0.8-1.25 s let the arms
	// drop to the sides and restarted, so a held guard read as the carried pose half the time
	if (bGuard && LGUE3::R7On())
		if (UAnimInstance* AI = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
			if (UAnimMontage* GM = AI->GetCurrentActiveMontage(); GM && AI->Montage_IsPlaying(GM) && AI->Montage_GetPosition(GM) >= 0.42f
				&& GM->SlotAnimTracks.Num() && GM->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() && GM->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference()
				&& GM->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference()->GetName().Contains(TEXT("Block")))
				AI->Montage_SetPlayRate(GM, 0.f);
	if (!bGuard && LGAnim::IsPlaying(this, TEXT("guard"))) LGAnim::Stop(this, TEXT("guard"));

	if (Takeoff > 0.f)
	{
		Takeoff -= Dt;
		if (Takeoff <= 0.f) { Takeoff = 0.f; DoJump(); }
	}
	ServeJump();
	if (LGWater::FireKept(this)) SurgeFire(); // (part 13: FIRE pressed a hand too early on a wet place)
	// release F9: a roll, sidestep or guard pressed outside the move's cancel window fires when it opens (0.2 s buffer)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		bServingPending = true;
		if (Now - PendingDodgeAt <= 0.2) Dodge();
		else if (Now - PendingSideAt <= 0.2) Sidestep(PendingSideDir);
		if (Now - PendingGuardAt <= 0.2 && bGuardHeld) Guard(true);
		bServingPending = false;
	}

	if (ZipLeft > 0.f)
	{
		const float K = FMath::Min(1.f, Dt / ZipLeft);
		FVector Step = (ZipTo - GetActorLocation()) * K;
		if (!bZipAir) Step.Z = 0.f;
		AddActorWorldOffset(Step, true);
		ZipLeft -= Dt;
		if (bZipAir) GetCharacterMovement()->Velocity.Z = 0.f;
		if (ZipLeft <= 0.f && GetCharacterMovement()->IsFalling()) GetCharacterMovement()->Velocity.Z = FMath::Max(GetCharacterMovement()->Velocity.Z, 150.f);
	}
	if (DodgeLeft > 0.f)
	{
		// Ash Roll: 3.3 m over 0.8 s, eased out
		const float T0 = DodgeTime / DodgeDuration;
		DodgeTime = FMath::Min(DodgeDuration, DodgeTime + Dt);
		DodgeLeft = DodgeDuration - DodgeTime;
		const auto Ease = [](float U) { return 1.f - (1.f - U) * (1.f - U); };
		AddActorWorldOffset(DodgeDir * DodgeDistance * (Ease(DodgeTime / DodgeDuration) - Ease(T0)), true);
	}
	if (SidestepTime >= 0.f)
	{
		// Flicker Step: 2.2 m in 0.26 s with a 13 cm hop
		const float T0 = SidestepTime;
		SidestepTime = FMath::Min(SideDuration, SidestepTime + Dt);
		const auto Ease = [](float U) { return 1.f - (1.f - U) * (1.f - U); };
		AddActorWorldOffset(SidestepDir * SideDistance * (Ease(SidestepTime / SideDuration) - Ease(T0 / SideDuration)), true);
		if (SidestepTime >= SideDuration) SidestepTime = -1.f;
	}
	if (!KnockVel.IsNearlyZero(1.f))
	{
		AddActorWorldOffset(KnockVel * Dt, true);
		KnockVel *= FMath::Exp(-Dt * 12.f);
	}
	// (Arin ends up inside rocks): whatever set him overlapping a rock, a wall or a hut (a roll or a
	// lunge that began touching it, a blow's knock, a pull, a scene's end), he is out of it before the frame is drawn
	// (LGSolid.h; lg.SolidPushOut 0 leaves him, for a before run)
	if (!bCinematic && ZipLeft <= 0.f && GetCharacterMovement()->MovementMode != MOVE_None && CVarSolidPushOut.GetValueOnGameThread() != 0 && LGSolid::PushOut(this) > 0.f) ++PushOuts;
	ULGPeopleStop::After(this); // (nor does a roll, a step, a lunge or a blow take him into a person)

	// his body stands upright whatever left it tilted (a rotation set from a direction with a rise in it, a physics
	// teleport): the actor keeps its yaw only. The authored flips and lunges turn his mesh's bones, never the actor
	AirHoldLeft = FMath::Max(0.f, AirHoldLeft - Dt);
	// A rider's steering input belongs to the mount. Its saddle owns bank and
	// facing, and ground turns would interrupt the ride montage.
	if (bCinematic && Cast<ALGDrakeFight>(GetAttachParentActor())) return;
	if (CVarAirUpright.GetValueOnGameThread() != 0)
	{
		const FRotator R = GetActorRotation();
		if (FMath::Abs(R.Pitch) > 0.05f || FMath::Abs(R.Roll) > 0.05f) { SetActorRotation(FRotator(0.f, R.Yaw, 0.f)); ++Straightened; }
	}
	if (GetCharacterMovement()->IsFalling()) TickAir(Dt);
	else TickGround(Dt);
	if (M && !M->bAir && M->Weapon == LGCore::EWeapon::Tethers && !M->bLoop) GetCharacterMovement()->Velocity *= FVector(0.f, 0.f, 1.f);
	// a locked foe that died releases the lock
	if (LockTarget.IsValid() && !GetLockTarget())
	{
		LockTarget.Reset();
		CameraRig->SetLockTarget(nullptr);
	}
}

void ALGCharacter::Note(const TCHAR* Id)
{
	ActionCounts.FindOrAdd(Id)++;
	LGAudio::Cause(this, FString(TEXT("arin.")) + Id, GetActorLocation());
	// every verb of Arin's body has its sound (the jump once, whether a plain, coyote or buffered one)
	static const TMap<FString, FName> Verbs = {
		{ TEXT("jump"), TEXT("jump") }, { TEXT("double"), TEXT("ember_step") }, { TEXT("roll"), TEXT("roll") }, { TEXT("sidestep"), TEXT("sidestep") },
		{ TEXT("slip"), TEXT("perfect_dodge") }, { TEXT("guard"), TEXT("guard_up") }, { TEXT("block"), TEXT("block") }, { TEXT("parry"), TEXT("parry") },
		{ TEXT("hurt"), TEXT("hurt") }, { TEXT("guard_break"), TEXT("guard_break") }, { TEXT("surge"), TEXT("surge") }, { TEXT("stop"), TEXT("scuff") },
		{ TEXT("turn"), TEXT("scuff") }, { TEXT("land_soft"), TEXT("land.soft") }, { TEXT("land_hard"), TEXT("land.hard") } };
	if (const FName* Ev = Verbs.Find(Id))
	{
		const bool bFeet = *Ev == TEXT("scuff") || *Ev == TEXT("land.soft") || *Ev == TEXT("land.hard") || *Ev == TEXT("roll") || *Ev == TEXT("sidestep");
		LGAudio::Event(this, *Ev, GetActorLocation() - (bFeet ? FVector(0, 0, 80.f) : FVector::ZeroVector), 1.f, Id);
	}
	if (FCString::Strcmp(Id, TEXT("glide")) == 0 && !GlideLoop) GlideLoop = LGAudio::EventLoop(this, TEXT("glide"), GetRootComponent(), 1.f);
}
