// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGEnemy.h"
#include "LGFlamesRuntime.h"
#include "LGSurgeFX.h"
#include "LGCore/LGBossStage.h"
#include "LGSolid.h"
#include "LGAudio.h"
#include "LGBossLook.h"
#include "PSOPrecache.h"
#include "LGFX.h"
#include "LGCameraRig.h"
#include "LGMotion.h"
#include "Components/PointLightComponent.h"
#include "LastGod.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCharacter.h"
#include "LGLaterOpen.h"
#include "LGComboComponent.h"
#include "LGGameMode.h"
#include "LGEventsRuntime.h"
#include "LGHelpRuntime.h"
#include "LGCameraGuard.h"
#include "LGChapter.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGAnim.h"
#include "LGCore/LGTokenCore.h"
#include "LGCore/LGRules.h"
#include "LGCore/LGDamageCurve.h"
#include "LGCore/LGDifficulty.h"
#include "LGCore/LGFoeFinish.h"
#include "LGCore/LGFall.h"
#include "LGCore/LGFrameBudget.h"
#include "LGCore/LGGraphicsPreset.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Scalability.h"
#include "LGSave.h"

static TAutoConsoleVariable<int32> CVarFoeHelmEyes(TEXT("lg.FoeHelmEyes"), 1, TEXT("1: a foe who wears a raider's own body and helm has eyes behind it (lg.HelmEyes 0 takes them from everybody); 0: the bare skin, as before"), ECVF_Default);
// a gone corpse stops ticking (0: the 1.0.39 behaviour, for a before and after)
static TAutoConsoleVariable<int32> CVarFoeFarTick(TEXT("lg.FoeFarTick"), 1, TEXT("1: a foe 25 m+ away and unseen poses its driver and body at 10 Hz; 0: every frame (1.0.39)"), ECVF_Default);
static TAutoConsoleVariable<float> CVarFoeMidTickM(TEXT("lg.FoeMidTickM"), 0.f, TEXT("1.0.44: a regular foe in view beyond this many metres, standing or chasing, poses its motion-matching driver at 20 Hz (0 = every frame; a device profile sets it)"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCorpseArmFall(TEXT("lg.CorpseArmFall"), 1, TEXT("1.0.49: 1: a foe killed in a finisher's pose stops posing, and an arm left raised falls to the snow over 0.35 s; 0: as 1.0.48 (Veyr's right arm stood up 2.47 m)"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarCorpseSleep(TEXT("lg.CorpseSleep"), 1, TEXT("1: a regular foe whose finish has taken it stops ticking (actor and components); 0: it ticks on hidden"), ECVF_Default);

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// Veyr, Chapter I's boss, a third more health, harder blows, shorter tells and recoveries, and in his second half a
	// quick second blow after most swings. 0 plays him as 1.0.26 did
	TAutoConsoleVariable<int32> CVarR35Boss(TEXT("lg.R35Boss"), 1, TEXT("Round 35: Veyr (Chapter I's boss) harder: health x1.3, blows 30/35, tells 0.88/0.68 s, recoveries 1.05/0.85 s, a follow-up blow in phase 2; 0 plays as 1.0.26"));
	// (-devR35Boss=0 on the command line too: -ExecCmds runs after the map's first stage has spawned Veyr)
	bool VeyrHard(const ALGEnemy* E)
	{
		static const int32 Cmd = [] { int32 V = -1; FParse::Value(LGLaunch::Line(), TEXT("devR35Boss="), V); return V; }();
		return E && E->GetKind() == ELGFoeKind::Veyr && (Cmd >= 0 ? Cmd != 0 : CVarR35Boss.GetValueOnGameThread() != 0);
	}

	// 0 plays as 1.0.27 (the before/after bot and perf runs on one build)
	TAutoConsoleVariable<int32> CVarR36Combat(TEXT("lg.R36Combat"), 1, TEXT("Round 36: poise for regular foes (no stun-lock), the Wickeye archer in place of the Hunter, the PULL target marker; 0 plays as 1.0.27"));
	TAutoConsoleVariable<int32> CVarR36Lights(TEXT("lg.R36Lights"), 1, TEXT("Round 36: the foes' lantern, tell and fire-orb lights become emissive glow; 0 brings back the point lights"));
	TAutoConsoleVariable<int32> CVarR37Scenes(TEXT("lg.R37Scenes"), 1, TEXT("1.0.29: the dying father propped on his hands for his lines (eye-level close-ups), the narration's keyed shots replaced, boss signature-move shots; 0 plays as 1.0.28"));
	// (pressure): 0 plays as 1.0.28
	TAutoConsoleVariable<int32> CVarR37Combat(TEXT("lg.R37Combat"), 1, TEXT("1.0.29: foe blows follow the chapter curve with the 12/25/30% caps, regular foes +15% health from Chapter III, a ranged attack slot beside the melee one, at most 2 active threats, a 0.45-0.8 s gap after a strike; 0 plays as 1.0.28"));
	int32 CmdInt(const TCHAR* Key) { int32 V = -1; FParse::Value(LGLaunch::Line(), Key, V); return V; }

	int32 NextFoeId = 0;
	// 0 brings back the old deaths (every kill plays a standing death clip, even on a body lying in the snow)
	// so the corpse watch and the deaths QA can show the difference on one build
	// round 4: 0 brings back the old deaths (a standing death clip on a body lying in the snow, the killing blow's reel
	// springing the body back up, the plain body's knock-back stagger as its death and the 0.45 s tip) so the corpse watch
	// and the deaths QA can show the difference on one build
	// UE-1: 2 (the default) adds the kept reel and the topple, the get-up check, the hauled-body lying test and the
	// last-resort guarantee (LGEnemy.h); 1 is round 4 as it shipped
	TAutoConsoleVariable<int32> CVarCorpseFix(TEXT("lg.CorpseFix"), 2, TEXT("2: UE-1 deaths (a corpse only goes down), 1: round 4 deaths (bodies stay down), 0: the release's deaths"));
	// how long he reels
	float StaggerTime(ELGStagger S)
	{
		switch (S)
		{
		case ELGStagger::Flinch: return 0.35f;
		case ELGStagger::Stagger: return 0.6f;
		case ELGStagger::Heavy: return 0.9f;
		case ELGStagger::Knockdown: return 1.4f;
		case ELGStagger::Launch: return 0.f;
		}
		return 0.35f;
	}
	constexpr float FoeGravity = 18.f, JuggleDecay = 0.88f, Getup = 0.6f, KnockdownTime = 1.4f;
}

static TAutoConsoleVariable<int32> CVarFoeWaitForPSOs(TEXT("lg.FoeWaitForPSOs"), 0,
	TEXT("1.0.37: 1 = a foe's body waits for its PSOs to compile before it is drawn (the engine's default; on a Mali-G57 it left foes unseen for 10-28 s); 0 = drawn at once"));

void ULGFoeMeshComponent::PrecachePSOs()
{
	// (no precache request of its own, so the proxy is never held back; ALGGameMode::WarmFoeBodies made the requests)
	if (CVarFoeWaitForPSOs.GetValueOnGameThread() != 0) { Super::PrecachePSOs(); return; }
#if UE_WITH_PSO_PRECACHING
	// (on the iPhone: with no request at all the engine's "precache was called" mark stayed unset
	// and the first foe body drawn raised a handled ensure, PSOPrecache.cpp:296, the drake gate's "runtime error"; an
	// empty request marks it called and holds nothing back)
	if (FApp::CanEverRender() && IsComponentPSOPrecachingEnabled())
	{
		TArray<FMaterialPSOPrecacheRequestID> NoRequests;
		SetMaterialPSOPrecacheData(NoRequests, FGraphEventArray());
	}
#endif
}

ALGEnemy::ALGEnemy(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULGFoeMeshComponent>(ACharacter::MeshComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	GetCapsuleComponent()->InitCapsuleSize(45.f, 100.f);
	// loop 11: foes never push the lens: the Pawn and CharacterMesh profiles block the Camera channel, so Arin's
	// spring arm snapped forward to any foe between him and the lens (a giant behind him put it at his feet, inside
	// Mardun's cloak: 7 of 9 boss frames held)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	Move->MaxWalkSpeed = 310.f;
	Move->MaxAcceleration = 1600.f;
	Move->BrakingDecelerationWalking = 1600.f;
	bUseControllerRotationYaw = false;

	Health = CreateDefaultSubobject<ULGHealthComponent>(TEXT("Health"));
	Weapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Weapon"));
	Weapon->SetupAttachment(GetMesh(), TEXT("hand_r"));
	Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Blade(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Blade.Succeeded()) Weapon->SetStaticMesh(Blade.Object);
	Weapon->SetRelativeLocation(FVector(0.f, 45.f, 0.f));
	Weapon->SetRelativeScale3D(FVector(0.05f, 0.95f, 0.1f));

	// the placeholder body: the UE5 mannequin copied into the project by Scripts/import_assets.py
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (Body.Succeeded())
	{
		GetMesh()->SetSkeletalMeshAsset(Body.Object);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -100.f), FRotator(0.f, -90.f, 0.f));
	}
	GetMesh()->SetReceivesDecals(false);
	GetMesh()->bAffectDistanceFieldLighting = false;
	// (lag on the phones): the engine's update-rate optimisation on the drawn body. A foe large on screen still
	// evaluates every frame; a small one in the distance every second or third frame, interpolated between
	GetMesh()->bEnableUpdateRateOptimizations = true;
	static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(TEXT("/Game/Characters/Mannequins/Anims/ABP_LastGodFoe"));
	if (Anim.Succeeded()) GetMesh()->SetAnimInstanceClass(Anim.Class);
	// the motion matching driver the body retargets its locomotion from (LGMotion.h)
	BodyDriver = LGMotion::CreateDriver(this);
}

void ALGEnemy::Configure(ELGFoeKind InKind, float InHealth)
{
	Kind = InKind;
	// (Plan B, COMBAT-DEPTH-REPORT 4.3): regular foes +15% health from Chapter III (bosses keep theirs)
	if (R37Combat() && !IsBoss())
		if (const ALGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALGGameMode>() : nullptr)
			InHealth = FMath::RoundToFloat(InHealth * LGCore::DamageCurve::RegularHealthScale(Mode->GetChapter()));
	// (LGCore/LGDifficulty.h): Warrior foes last longer (Story: x1); a QA spawn of 5000+ is left alone
	if (InHealth < 5000.f) InHealth = FMath::RoundToFloat(InHealth * LGCore::Difficulty::HealthScale(ULGSaveSubsystem::Difficulty(this), IsBoss()));
	// (r2: the Drowned King's fight is a duel of 2-3 minutes for an average thumb, LGCore::MardunFight::HealthScale)
	if (Kind == ELGFoeKind::Mardun && InHealth < 5000.f && MardunFightOn()) InHealth = FMath::RoundToFloat(InHealth * LGCore::MardunFight::HealthScale);
	// (and Veyr's three phases are a longer fight)
	if (Kind == ELGFoeKind::Veyr && InHealth < 5000.f && VeyrPhased()) InHealth = FMath::RoundToFloat(InHealth * LGCore::VeyrFight::HealthScaleFor(VeyrFair(this)));
	// rule 11: after five deaths on one beat its foes carry a little less
	if (const ULGAttackTokenSubsystem* Tok = GetWorld() ? GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr; Tok && InHealth < 5000.f && (FoeRules() & LGCore::FoeBrain::Help)) InHealth = FMath::RoundToFloat(InHealth * Tok->Help().FoeHealth);
	Health->ResetHealth(Kind == ELGFoeKind::Veyr && InHealth < 5000.f ? FMath::RoundToFloat(InHealth * LGCore::VeyrTuningFor(1, VeyrHard(this)).HealthScale) : InHealth);
	if (Kind == ELGFoeKind::Veyr)
	{
		// Veyr stands about 4.6 m: the mannequin scaled up, a slower, heavier walk
		SetActorScale3D(FVector(2.35f));
		GetCharacterMovement()->MaxWalkSpeed = 240.f;
	}
	// the bosses' size comes with their look (Content/Data/Bosses.json); the spawner configures before the
	// actor finishes spawning, so BeginPlay dresses the right kind (configured after, and every Part 1 foe
	// spawned as a plain raider)
	if (IsBoss())
		if (const float S = ULGBossLook::ScaleFor(LookKey()); S != 1.f) SetActorScale3D(FVector(S));
}

FString ALGEnemy::LookKey() const
{
	if (!LookOverride.IsEmpty()) return LookOverride;
	switch (Kind)
	{
	case ELGFoeKind::Veyr: return TEXT("Veyr");
	case ELGFoeKind::Mardun: return TEXT("Mardun");
	case ELGFoeKind::Thornwarden: return TEXT("Thornwarden");
	case ELGFoeKind::Drowned: return TEXT("Drowned");
	case ELGFoeKind::Thornling: return TEXT("Thornling");
	case ELGFoeKind::Warden: return TEXT("Warden");
	case ELGFoeKind::Shieldbearer: return TEXT("Shieldbearer");
	// the raiders and hunters dress from Bosses.json too when it has them (hero bodies; three raider variants)
	case ELGFoeKind::Hunter: return TEXT("Hunter");
	case ELGFoeKind::Raider: return FString::Printf(TEXT("Raider%d"), FoeId % 3);
	default: return FString();
	}
}

bool ALGEnemy::R36Combat()
{
	static const int32 Cmd = CmdInt(TEXT("devR36Combat="));
	return Cmd >= 0 ? Cmd != 0 : CVarR36Combat.GetValueOnGameThread() != 0;
}

bool ALGEnemy::R37Scenes()
{
	static const int32 Cmd = CmdInt(TEXT("devR37Scenes="));
	return R36Combat() && (Cmd >= 0 ? Cmd != 0 : CVarR37Scenes.GetValueOnGameThread() != 0);
}

bool ALGEnemy::R37Combat()
{
	static const int32 Cmd = CmdInt(TEXT("devR37Combat="));
	return R36Combat() && (Cmd >= 0 ? Cmd != 0 : CVarR37Combat.GetValueOnGameThread() != 0);
}

float ALGEnemy::CurveBlow(const UObject* WorldContext, const ALGEnemy* From, float Amount, bool bUnblockable, float ArinMaxHealth)
{
	if (Amount <= 0.f) return Amount;
	const float FullHealth = ArinMaxHealth;
	// Warrior's blows, and the caps grown with them (Story: x1, as 1.0.30)
	const LGCore::Difficulty::EMode Mode31 = ULGSaveSubsystem::Difficulty(WorldContext);
	if (!R37Combat()) return Amount * LGCore::Difficulty::DamageScale(Mode31);
	Amount *= LGCore::Difficulty::DamageScale(Mode31);
	// (LGCore/LGBossMoves.h: the five gods' share, for what has no name of its own: the grab, the leap, the blow out of the rush;
	// their named blows bring theirs from LGFoes.cpp)
	if (From && From->GetKindAttack().IsNone()) Amount *= LGCore::BossMoves::BlowShare(TCHAR_TO_UTF8(*From->LookKey()), Mode31);
	ArinMaxHealth *= LGCore::Difficulty::CapScale(Mode31);
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
	const int32 Chapter = Mode ? Mode->GetChapter() : 1;
	using LGCore::DamageCurve;
	const float Blow = DamageCurve::Blow(Amount, Chapter, DamageCurve::Classify(From && From->IsBoss(), bUnblockable), ArinMaxHealth);
	// (on the iPhone: the Raincaller Captain, a Lantern-Warden held through his own last scene, landed
	// 296 blows of 15 over ten minutes and the expert bot fell nine times: a fight's headline foe that is not a boss hits
	// lighter, LGCore::BossStage::HeadlineBlow)
	const float Felt = From && From->bLastSceneOverride && !From->IsBoss() ? Blow * LGCore::BossStage::HeadlineBlow : Blow;
	// (LGCore/LGFoeBrain.h rule 2): never over a quarter of his full health from a foe, 40% from a boss, on any mode
	return From && From->Rule(LGCore::FoeBrain::Tells) ? LGCore::FoeBrain::CapBlow(Felt, From->IsBoss(), FullHealth) : Felt;
}

bool ALGEnemy::R36Lights()
{
	static const int32 Cmd = CmdInt(TEXT("devR36Lights="));
	return Cmd >= 0 ? Cmd != 0 : CVarR36Lights.GetValueOnGameThread() != 0;
}

namespace
{
	LGCore::Poise::EArch PoiseArch(ELGFoeKind K, bool bShield)
	{
		using A = LGCore::Poise::EArch;
		switch (K)
		{
		case ELGFoeKind::Raider: return A::Raider;
		case ELGFoeKind::Hunter: return A::Wickeye;
		case ELGFoeKind::Shieldbearer: return bShield ? A::Shieldbearer : A::ShieldbearerBare;
		case ELGFoeKind::Warden: return A::Warden;
		case ELGFoeKind::Drowned: return A::Drowned;
		case ELGFoeKind::Thornling: return A::Thornling;
		default: return A::Other;
		}
	}
}

void ALGEnemy::BeginPlay()
{
	Super::BeginPlay();
	LGMotion::SetupDriver(this);
	FoeId = ++NextFoeId;
	// the Ashbound raiders (hooded, open helm, heavy armour) in turn; Veyr wears the heaviest
	// (loop 22 tried only the armoured variants: they read as "a smooth bronze mannequin" instead; all three again)
	static const TCHAR* Variants[3] = { TEXT("RaiderA"), TEXT("RaiderB"), TEXT("RaiderC") };
	const TCHAR* Variant = Kind == ELGFoeKind::Veyr ? TEXT("RaiderC") : Variants[FoeId % 3];
	// (a spawn that names one of the three wears it as it is: hood and cape, no lantern, no hero body over it)
	bool bPlain = false;
	for (const TCHAR* V : Variants) if (LookOverride == V) { Variant = V; bPlain = true; }
	// broader through the chest and shoulders than the MPFB base (loops 14-16: "thin, skinny figures")
	if (LG::ApplyCharacter(GetMesh(), Variant)) GetMesh()->SetRelativeScale3D(FVector(1.09f, 1.09f, 1.03f));
	// the Ashbound carry lanterns that burn without oil, on stolen warmth: a small iron cage at the left hip with a
	// cold pale flame and its own light (the story's mark of them, and a lit accent on a dark silhouette)
	if (!bPlain && (Kind == ELGFoeKind::Raider || Kind == ELGFoeKind::Hunter || Kind == ELGFoeKind::Warden || Kind == ELGFoeKind::Shieldbearer)) AddLantern();
	SetupKind();
	PoiseState.Reset(LGCore::Poise::MaxFor(PoiseArch(Kind, bShield)));
	// a kind with an entry in Bosses.json wears its own body and parts
	if (const FString Key = LookKey(); !Key.IsEmpty() && !bPlain)
	{
		ULGBossLook* L = NewObject<ULGBossLook>(this, TEXT("BossLook"));
		L->RegisterComponent();
		if (L->Dress(GetMesh(), Key))
		{
			Look = L;
			// the giants' motion matching runs slower, so their strides match their walking speed (no foot skate)
			if (BodyDriver && GetActorScale3D().X > 1.2f) BodyDriver->GlobalAnimRateScale = FMath::Clamp(1.25f / GetActorScale3D().X, 0.35f, 1.f);
		}
		else L->DestroyComponent();
	}
	if (IsBoss() && Look)
	{
		// measured once on the dressed reference pose, capped so a wide pose or a long weapon cannot balloon it
		CachedBodyH = FMath::Min(BodyHeight() / 100.f * 0.95f, 1.96f * GetActorScale3D().Z * 2.5f);
		CachedBodyR = FMath::Min(GetCapsuleComponent()->GetScaledCapsuleRadius() / 100.f, 1.4f);
		UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s body volume: h %.2f r %.2f (scale %.2f)"), *GetName(), GetBodyHeight(), GetBodyRadius(), GetActorScale3D().X);
	}
	// in the camera's rim light (ALGCharacter's RimLight, lighting channel 1)
	GetMesh()->LightingChannels.bChannel1 = true;
	GetMesh()->MarkRenderStateDirty();
	// ("the same blank orange slits on a Raincaller" in play, part 11): a foe who wears a raider's own body and
	// its helm looks out of it with eyes, as a scene's people do (LGCore::FrameBudget::HelmEyesFor). That is the foe with no
	// look of his own, and the one whose look leaves him that body and puts only a cloth on his head (part 13's guards: their
	// wrap leaves the eyes free). Not a hero body, not a boss with a helm or a mane of his own on the head bone.
	// After the lighting channel, which the sheet takes from the body
	if (CVarFoeHelmEyes.GetValueOnGameThread() != 0 && GetMesh()->GetSkeletalMeshAsset())
	{
		FString Worn = GetMesh()->GetSkeletalMeshAsset()->GetName();
		Worn.RemoveFromStart(TEXT("SKM_"));
		bool bOtherHead = false;
		if (Look)
		{
			TInlineComponentArray<UStaticMeshComponent*> OnHim(this);
			for (const UStaticMeshComponent* C : OnHim)
				bOtherHead |= C && C->GetAttachParent() == GetMesh() && C->GetAttachSocketName() == TEXT("head") && C->GetStaticMesh() && !LGCore::FrameBudget::HelmEyesUnder(TCHAR_TO_UTF8(*C->GetStaticMesh()->GetName()));
		}
		const int32 HelmSlot = GetMesh()->GetMaterialIndex(TEXT("Metal"));
		const bool bHelmOff = HelmSlot == INDEX_NONE || !GetMesh()->IsMaterialSectionShown(HelmSlot, 0);
		if (const char* Eyes = LGCore::FrameBudget::HelmEyesFor(TCHAR_TO_UTF8(*Worn), bHelmOff, bOtherHead, false))
			LGUE3::AddHelmEyes(GetMesh(), UTF8_TO_TCHAR(Eyes), LGCore::FrameBudget::HelmEyesFoeCullM * 100.f);
	}
	// a bearded raider axe (Scripts/blender_raider_weapons.py, original) in place of the placeholder cube; it is
	// modelled along +X with the head toward +Z, so a quarter turn lays the haft along the hand's +Y as the cube was
	if (UStaticMesh* Axe = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Weapons/SM_RaiderAxe.SM_RaiderAxe"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Weapon->SetStaticMesh(Axe);
		Weapon->SetRelativeLocation(FVector::ZeroVector);
		Weapon->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		Weapon->SetRelativeScale3D(FVector(Kind == ELGFoeKind::Veyr ? 1.55f : 1.3f));
		for (int32 I = 0; I < Weapon->GetNumMaterials(); ++I)
		{
			const FString Slot = Weapon->GetMaterialSlotNames().IsValidIndex(I) ? Weapon->GetMaterialSlotNames()[I].ToString() : FString();
			for (const TCHAR* Kind_ : { TEXT("Iron"), TEXT("Timber"), TEXT("Leather") })
				if (Slot.Contains(Kind_))
					if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Materials/MI_Env%s.MI_Env%s"), Kind_, Kind_), nullptr, LOAD_NoWarn | LOAD_Quiet))
						Weapon->SetMaterial(I, M);
		}
	}
	// a hero body swings the weapon modelled in its own mesh
	if (Look && Look->HasOwnWeapon()) Weapon->SetVisibility(false);
	if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->Register(this);
	Strafe = (FoeId % 2) ? 0.7f : -0.7f;
	ApplyBodyBudget();
}

// every foe drew LOD 0 at play distance (52-59k vertices, 17-18 sections, 8 bone influences, cloth on two sections) in
// the base pass and again in the shadow pass. A tier sets the regular foes' lowest LOD (lg.FoeMinLOD) and their cloth
// (lg.FoeCloth) in its device profile; bosses keep theirs (lg.BossMinLOD). LOD 2 of the Ashbound bodies is 15-18k
// vertices, 6 influences and no cloth.
static TAutoConsoleVariable<int32> CVarFoeMinLOD(TEXT("lg.FoeMinLOD"), 0, TEXT("1.0.44: the lowest LOD a regular foe's body draws (0 = all; a device profile sets it)"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarBossMinLOD(TEXT("lg.BossMinLOD"), 0, TEXT("1.0.44: the lowest LOD a boss's body draws (0 = all)"), ECVF_Default);
static TAutoConsoleVariable<int32> CVarFoeCloth(TEXT("lg.FoeCloth"), 1, TEXT("the foes' cloth: 0 not simulated, 1 where the body draws LOD 0 (1.0.50: a regular foe held to LOD 1 or 2 has none, it tore there), 2 always (a test)"), ECVF_Default);

void ALGEnemy::ApplyBodyBudget()
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || !Body->GetSkeletalMeshAsset()) return;
	int32 Want = IsBoss() ? CVarBossMinLOD.GetValueOnGameThread() : CVarFoeMinLOD.GetValueOnGameThread();
#if PLATFORM_ANDROID || PLATFORM_IOS
	// the Smooth preset draws the regular foes from LOD 1 on any phone; a device profile may ask for more, never less
	if (!IsBoss() && LGCore::Preset::Clamp(ULGSaveSubsystem::SavedPreset()) == LGCore::Preset::Smooth) Want = FMath::Max(Want, 1);
#endif
	const int32 Lods = Body->GetNumLODs();
	const int32 MinLod = FMath::Clamp(Want, 0, FMath::Max(0, Lods - 1));
	if (MinLod > 0 || Body->bOverrideMinLod) Body->OverrideMinLOD(MinLod);
	const bool bCloth = LGCore::FrameBudget::SimulatesCloth(CVarFoeCloth.GetValueOnGameThread(), IsBoss(), MinLod);
	if (Body->bDisableClothSimulation == bCloth) { Body->bDisableClothSimulation = !bCloth; }
}

void ALGEnemy::EndPlay(const EEndPlayReason::Type Reason)
{
	if (State == ELGFoeState::Held) UE_LOG(LogLastGod, Warning, TEXT("LGEnemy %s ended play while held (reason %d)"), *GetName(), static_cast<int32>(Reason));
	if (IsBoss() || IsGiant()) LogMardunSummary(TEXT("end"));
	if (Kind == ELGFoeKind::Thornwarden && !bBossSummaryLogged) LogThornSummary(TEXT("end"));
	if (Kind == ELGFoeKind::Mardun) MardunLightHook(false);
	if (MardunFinish.Active() || bMardunSlowed) { MardunFinish.Abort(); EndMardunFinish(Arin()); }
#if !UE_BUILD_SHIPPING
	if (IsDead() && WatchClock >= 0.f && !(WatchFlags & 8)) WatchCorpse(-1.f);
#endif
	if (UWorld* W = GetWorld())
		if (ULGAttackTokenSubsystem* Tokens = W->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->Unregister(this);
	Super::EndPlay(Reason);
}

float ALGEnemy::BodyHeight() const
{
	return GetMesh() ? static_cast<float>(GetMesh()->Bounds.BoxExtent.Z) * 2.f : 0.f;
}

bool ALGEnemy::IsGiant() const
{
	return GetActorScale3D().X > 1.5f || BodyHeight() > 330.f;
}

bool ALGEnemy::IsDead() const
{
	return !Health || Health->IsDead();
}

float ALGEnemy::GetHealthFraction() const
{
	return Health ? Health->GetFraction() : 0.f;
}

FText ALGEnemy::GetDisplayName() const
{
	if (!NameOverride.IsEmpty()) return NameOverride;
	switch (Kind)
	{
	case ELGFoeKind::Raider: return NSLOCTEXT("LastGod", "Raider", "Ashbound Raider");
	case ELGFoeKind::Hunter: return R36Combat() ? NSLOCTEXT("LastGod", "Wickeye", "Ashbound Wickeye") : NSLOCTEXT("LastGod", "Hunter", "Ashbound Hunter");
	case ELGFoeKind::Veyr: return NSLOCTEXT("LastGod", "Veyr", "Veyr, the Hollow Warden");
	case ELGFoeKind::Drowned: return NSLOCTEXT("LastGod", "Drowned", "The Drowned");
	case ELGFoeKind::Warden: return NSLOCTEXT("LastGod", "Warden", "Ashbound Lantern-Warden");
	case ELGFoeKind::Shieldbearer: return NSLOCTEXT("LastGod", "Shield", "Ashbound Shieldbearer");
	case ELGFoeKind::Thornling: return NSLOCTEXT("LastGod", "Thornling", "Thornling");
	case ELGFoeKind::Mardun: return NSLOCTEXT("LastGod", "Mardun", "Mardun, the Drowned King");
	case ELGFoeKind::Thornwarden: return NSLOCTEXT("LastGod", "Thornwarden", "The Thornwarden");
	}
	return FText::GetEmpty();
}

// radius and height of the body the chain sweep can strike
// release AIR-05: v0.6 shrank the boss scales to fit the taller hero meshes, so a hit volume from the scale alone was a
// fraction of the visible body: a dressed boss uses the larger of the scale volume and its measured mesh
float ALGEnemy::GetBodyRadius() const { return IsBoss() ? FMath::Max(0.34f * GetActorScale3D().X, CachedBodyR) : 0.45f; }
float ALGEnemy::GetBodyHeight() const { return IsBoss() ? FMath::Max(1.96f * GetActorScale3D().Z, CachedBodyH) : Kind == ELGFoeKind::Hunter ? 2.05f : 2.f; }
bool ALGEnemy::IsSmallKind() const
{
	if (IsBoss()) return false;
	switch (Kind)
	{
	case ELGFoeKind::Raider: case ELGFoeKind::Hunter: case ELGFoeKind::Drowned: case ELGFoeKind::Warden: case ELGFoeKind::Thornling: return true;
	case ELGFoeKind::Shieldbearer: return !bShield;
	default: return false;
	}
}

bool ALGEnemy::IsOpen() const
{
	if (IsDead() || bAir || State == ELGFoeState::Held || !IsSmallKind()) return false;
	return OpenLeft > 0.f || GetHealthFraction() <= 0.3f || State == ELGFoeState::Down || State == ELGFoeState::Getup;
}

void ALGEnemy::AddBreak(float Amount)
{
	if (!IsBigFoe() || IsDead() || Amount <= 0.f || BreakLock > 0.f || BrokenLeft > 0.f) return;
	Break = FMath::Min(100.f, Break + Amount);
	if (Break < 100.f) return;
	BrokenLeft = 3.f;
	SetState(ELGFoeState::Stagger, 3.f);
	PoiseTimer = 3.f;
	KindAttack = NAME_None;
	bLunge = false;
	// (he reels, then hangs there for the rest of it, LGFoeBody.cpp RestAgain; without the clips as before)
	const bool bHangs = CanPose(LGCore::FoePose::EMoment::Broken);
	if (bHangs || LGAnim::Play(this, TEXT("Foe_Open"), 3.f) <= 0.f) LGAnim::Play(this, TEXT("Foe_Hit"), 1.f);
	if (bHangs) DropPose(); // (whatever he was resting in is over)
	UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s broken (Pyre Bind open for 3 s)"), *GetName());
}

void ALGEnemy::SetHeld()
{
	if (IsDead()) return;
	bHeldSlam = false;
	State = ELGFoeState::Held;
	bAir = false;
	KindAttack = NAME_None;
	bLunge = false;
	Knock = FVector::ZeroVector;
	MagnetLeft = 0.f;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	StopAnimMontage();
	if (LGAnim::Play(this, TEXT("Foe_Seized"), 1.2f) <= 0.f) LGAnim::Play(this, TEXT("Foe_Hit"), 1.f);
}

void ALGEnemy::PoseHeldSlam()
{
	if (State != ELGFoeState::Held || IsDead()) return;
	// Turn into the existing lying pose during the downward stroke, before
	// damage can choose a death clip from the body actually shown on screen.
	bHeldSlam = LGMotion::HoldOnDriver(this, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/AM_M_ragdoll_getup_stand_B.AM_M_ragdoll_getup_stand_B"), .18f);
	if (bHeldSlam) { bDriverGetup = true; StopAnimMontage(); }
}

void ALGEnemy::ReleaseHeld(bool bThrown, const FVector& Velocity)
{
	// killed in the grab (Rough-Up's blows, Hearthbreak's slam), the body still leaves it: thrown it flies and
	// lands as a corpse, dropped it falls (before, the release found it no longer Held and left it hanging where the
	// grab had it until the corpse settled)
	if (IsDead() && bDiedHeld)
	{
		bDiedHeld = false;
		if (bCorpseChecked) return; // (already settled on the ground: its movement and collision are off for good)
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		GetCharacterMovement()->GravityScale = FoeGravity / 9.8f;
		if (bThrown)
		{
			bAir = true;
			AirGroundedFor = 0.f;
			LaunchCharacter(Velocity, true, true);
		}
		return;
	}
	if (State != ELGFoeState::Held) return;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, IsDead() ? ECR_Ignore : ECR_Block);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (!bHeldSlam || bThrown) LGAnim::Play(this, TEXT("Foe_Thrown"), 0.9f);
	if (IsDead()) { State = ELGFoeState::Dead; return; }
	if (bThrown)
	{
		bAir = true;
		AirGroundedFor = 0.f;
		State = ELGFoeState::Air;
		GetCharacterMovement()->GravityScale = FoeGravity / 9.8f;
		LaunchCharacter(Velocity, true, true);
	}
	else ForceDown(1.6f);
	bHeldSlam = false;
}

void ALGEnemy::ForceDown(float Seconds)
{
	if (IsDead()) return;
	bAir = false;
	SetState(ELGFoeState::Down, Seconds);
}

float ALGEnemy::GetFeetZ() const { return GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }

ALGCharacter* ALGEnemy::Arin() const
{
	return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

static TAutoConsoleVariable<int32> CVarFoeAggro(TEXT("lg.FoeAggro"), 2, TEXT("2 (1.0.41): unleashed, no slots, each foe on its own clock; 1: 1.0.40's pressing foes; 0: 1.0.39's pacing"), ECVF_Default);
bool ALGEnemy::Aggro() { return CVarFoeAggro.GetValueOnGameThread() != 0; }
bool ALGEnemy::Unleashed() { return LGCore::Difficulty::Unleashed(CVarFoeAggro.GetValueOnGameThread()); }
static int32 GAttackStarts = 0, GGuards = 0, GPunishes = 0, GDodges = 0, GBossAnswers = 0, GLanded = 0;
int32 ALGEnemy::AttackStarts() { return GAttackStarts; }
int32 ALGEnemy::Guards() { return GGuards; }
int32 ALGEnemy::Punishes() { return GPunishes; }
int32 ALGEnemy::Dodges() { return GDodges; }
int32 ALGEnemy::BossAnswers() { return GBossAnswers; }
int32 ALGEnemy::Landed() { return GLanded; }

// the pace of the regular foes still standing (LGCore::Difficulty::ThinningPace: the last ones come harder); a boss 1
float ALGEnemy::ThinPace() const
{
	if (IsBoss()) return 1.f;
	const ULGAttackTokenSubsystem* Tokens = GetWorld() ? GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>() : nullptr;
	if (!Tokens) return 1.f;
	int Alive = 0;
	for (const ALGEnemy* E : Tokens->GetAlive()) if (!E->IsBoss()) ++Alive;
	return LGCore::Difficulty::ThinningPace(Alive);
}

// the foe's role for its defense (LGCore::Difficulty::PickDefense): the captain-sized foes are elites
LGCore::Difficulty::ERole ALGEnemy::Role() const
{
	using R = LGCore::Difficulty::ERole;
	if (Health && Health->GetMaxHealth() >= 300.f) return R::Elite;
	switch (Kind)
	{
	case ELGFoeKind::Hunter: return IsWickeye() ? R::Ranged : R::Skirmisher;
	case ELGFoeKind::Warden: return R::Ranged;
	case ELGFoeKind::Shieldbearer: case ELGFoeKind::Drowned: case ELGFoeKind::Thornling: return R::Brute;
	default: return R::Fodder;
	}
}

// (a foe under blows only stood and took them): a foe meets a blow. A fresh foe closing in
// may guard the opening light blow of a string; a foe struck ComboBreakAfter times in a row meets the next blow by its role
// (guard, roll, back-step, side-step) and strikes back. A boss never dodges: after BossBreakAfter in a row it cuts its
// recovery short, armoured against a heavy, and answers at once. True when the blow was met (it does not land)
// 1.0.41 QA: why a blow was not met (the chapter bot's "defend_rejects")
TMap<FString, int32>& ALGEnemy::DefendRejects() { static TMap<FString, int32> M; return M; }
void ALGEnemy::NoteReject(const FString& Why) { ++DefendRejects().FindOrAdd(Why); }

bool ALGEnemy::TryDefend(const FLGHit& Hit, float Since)
{
	using D = LGCore::Difficulty;
	HitsInRow = Since <= D::ComboGap ? HitsInRow + 1 : 1;
	if (HammerFinisher.bWon) return false; // the finisher's blow is never turned aside
	if (MardunFinish.Active()) return false; // nor the Drowned King's beatdown
	if (EvadeLeft > 0.f) return true; // (mid-roll or mid-step: the blow passes through air)
	// 1.0.42: a boss struck MaxHitsInRow times in a row is out of reach until his escape (the next blow within HitGap
	// would make it five): never more than four in a row, whatever holds his escape back a tick (a phase howl, a hit-stop)
	if (IsBoss() && bBossProfileSet && BossMovesState.InRow >= LGCore::BossMoves::MaxHitsInRow && GetWorld()->GetTimeSeconds() - BossMovesState.LastHit <= LGCore::BossMoves::HitGap) return true;
	if (!Unleashed() || bDummy || bAir) { if (Unleashed() && !bDummy) NoteReject(TEXT("air")); return false; }
	const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
	if (Mode && Mode->GetStage() == ELGStage::Attack) return false; // (the opening village fight: the first lessons land)
	const D::EMode M = ULGSaveSubsystem::Difficulty(this);
	if (IsBoss())
	{
		if (HitsInRow > D::BossBreakAfter(M))
		{
			PoiseTimer = FMath::Max(PoiseTimer, D::BossArmour);
			bCounter = true;
			HitsInRow = 0;
			if (InOpening()) bCounter = true; // (rule 3: his opening is Arin's to the end)
			else
			if (State == ELGFoeState::Recover) SetState(ELGFoeState::Chase);
			++GBossAnswers;
			// (gate: a boss's answer is his defence; aurvane2 read "0 defences" because only guards and dodges
			// were logged, and a boss never guards or dodges)
			UE_LOG(LogLastGod, Log, TEXT("FoeDefence: %s answer at frame %llu (game %.2f s)"), *GetName(), (unsigned long long)GFrameCounter, GetWorld()->GetTimeSeconds());
		}
		return false;
	}
	// (never what the player earned: a foe thrown, down, held, open to a grab, its poise broken; nor one winding up or
	// striking, whose blow he is reading)
	// (an unleashed foe is mid-wind-up most of the time, and a blow in its first 60% may make it drop the swing
	// to block or step out; the strike itself, and a late wind-up, stay committed)
	if (InOpening() || (Resting() && PosePlay.Clip)) { NoteReject(TEXT("opening")); return false; } // (rule 3; and nobody guards from his knees)
	const bool bEarlyWindup = State == ELGFoeState::Windup && WindupElapsed < 0.6f * (WindupElapsed + FMath::Max(0.f, Timer));
	if (State != ELGFoeState::Chase && State != ELGFoeState::Idle && State != ELGFoeState::Recover && State != ELGFoeState::Stagger && !bEarlyWindup) { NoteReject(FString::Printf(TEXT("state_%d"), static_cast<int32>(State))); return false; }
	if (OpenLeft > 0.f || BrokenLeft > 0.f || PoiseState.IsBroken()) { NoteReject(OpenLeft > 0.f ? TEXT("open") : BrokenLeft > 0.f ? TEXT("broken") : TEXT("poise_broken")); return false; }
	const FString Id = Hit.MoveId.ToString();
	if (Id == TEXT("EM") || Id == TEXT("ER") || Id == TEXT("EP") || Id == TEXT("fury") || Hit.Source == ELGSource::Wall) { NoteReject(TEXT("power_move")); return false; }
	// (a light sword or chain blow: Arin fights with the chains from the gorge on)
	const bool bLight = (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain) && !Hit.bBreakPoise && (Hit.Stagger == ELGStagger::Flinch || Hit.Stagger == ELGStagger::Stagger);
	const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, (Hit.From - GetActorLocation()).Rotation().Yaw));
	D::EDefense Def = D::EDefense::None;
	if (bLight && (State == ELGFoeState::Chase || State == ELGFoeState::Idle || bEarlyWindup) && Since >= D::GuardFresh && Off <= 60.f && FMath::FRand() < D::GuardChance(M)) Def = D::EDefense::Guard;
	else if (HitsInRow > D::ComboBreakAfter(M) && FMath::FRand() < D::ComboBreakChance(M)) Def = D::PickDefense(Role(), FMath::FRand());
	// rule 6: the string he always opens with: from its third blow on the guard is up (a heavy breaks it)
	if (MyHabit == LGCore::FoeBrain::EHabit::SameString && bLight && Off <= 60.f)
		if (ULGAttackTokenSubsystem* Book = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Book && Book->StringSoFar() >= 3) { Def = D::EDefense::Guard; MyHabit = LGCore::FoeBrain::EHabit::None; Book->Habit.AnswerLanded(); }
	if (Def == D::EDefense::None) { NoteReject(HitsInRow > D::ComboBreakAfter(M) ? TEXT("break_roll") : bLight ? TEXT("in_row_or_guard_roll") : FString::Printf(TEXT("not_light_src%d_stg%d"), static_cast<int32>(Hit.Source), static_cast<int32>(Hit.Stagger))); return false; }
	// a guard turns only a light blow from the front: a heavy breaks it (the blow lands and its reel plays), fire is dodged
	if (Def == D::EDefense::Guard && Hit.Source == ELGSource::Fire) Def = D::EDefense::BackStep;
	if (Def == D::EDefense::Guard && (!bLight || Off > 75.f)) { NoteReject(TEXT("guard_side")); return false; }
	if (Def == D::EDefense::Guard && !D::GuardHolds(Health->GetHealth(), Hit.Damage)) { NoteReject(TEXT("last_guard")); return false; } // (nobody dies on his guard untold)
	const FVector Away = (GetActorLocation() - Hit.From).GetSafeNormal2D();
	if (Def == D::EDefense::Guard)
	{
		const FVector At = Hit.Contact.IsZero() ? GetActorLocation() + FVector(0, 0, 110.f) : Hit.Contact;
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), At, FRotator::ZeroRotator, 0.35f, 0.5f);
		LGAudio::Event(this, TEXT("block"), At, 1.f, TEXT("foe guard"));
		Health->ApplyDamage(D::ThroughGuard(Hit.Damage));
		Shove(Away, 1.2f);
		LeanDir = Away;
		LeanDeg = 18.f;
		TwistDeg = 0.f;
		LeanTime = 0.f;
		// (a hero body had no clip for it and stood there; LGFoeBody.cpp)
		if (!ShowPose(LGCore::FoePose::EMoment::Guard, 1.f) && LGAnim::Play(this, TEXT("Foe_Block"), 0.55f) <= 0.f) LGAnim::Play(this, TEXT("Foe_Ready"), 0.55f);
		++GGuards;
	}
	else
	{
		const float Side = (FoeId + Swings) % 2 ? 1.f : -1.f;
		const FVector Across = FVector(-Away.Y, Away.X, 0.f) * Side;
		const FVector Dir = Def == D::EDefense::BackStep ? Away : Def == D::EDefense::SideStep ? (Across + Away * 0.3f).GetSafeNormal2D() : (Away + Across * 0.8f).GetSafeNormal2D();
		Shove(Dir, D::EvadeSpeed(Def));
		EvadeLeft = D::EvadeSeconds;
		if (Def == D::EDefense::Roll) LGAnim::Play(this, TEXT("Foe_Dodge"), 0.6f);
		++GDodges;
	}
	// (store captures): each defence with its frame, so a cut can name what the foe does and when
	UE_LOG(LogLastGod, Log, TEXT("FoeDefence: %s %s at frame %llu (game %.2f s)"), *GetName(), Def == D::EDefense::Guard ? TEXT("guard") : Def == D::EDefense::Roll ? TEXT("roll") : Def == D::EDefense::BackStep ? TEXT("backstep") : TEXT("sidestep"), (unsigned long long)GFrameCounter, GetWorld()->GetTimeSeconds());
	if (State == ELGFoeState::Windup) { KindAttack = NAME_None; bLunge = false; }
	if (State != ELGFoeState::Chase) SetState(ELGFoeState::Chase);
	bCounter = true;
	HitsInRow = 0;
	return true;
}

void ALGEnemy::SetState(ELGFoeState NewState, float Duration)
{
	const float Authored = Duration; // (the caller's own number, before the mode)
	// 1.0.42: a boss finished (a finisher, Pyre Bind) or dead: the fight's boss-moves summary, once
	if ((NewState == ELGFoeState::Finished || NewState == ELGFoeState::Dead) && IsBoss()) { if (InBossMove()) EndBossMove(); CustomTimeDilation = 1.f; LogBossSummary(TEXT("finished")); }
	if (NewState == ELGFoeState::Windup && State != ELGFoeState::Windup && !bDummy) ++GAttackStarts;
	if (NewState == ELGFoeState::Windup && State != ELGFoeState::Windup && Kind == ELGFoeKind::Mardun) ++MardunProbe.Attacks; // (the fight probe)
	// 1.0.31 (LGCore/LGDifficulty.h): on Warrior every wind-up is a little quicker (never under 0.5 s) and every recovery
	// shorter, so foes press; Story leaves both as they were
	// (r2: not the Drowned King: his wind-ups and recoveries are his own, the difficulty already in them, LGCore/LGMardunFight.h;
	// lg.FoeAggro's half-second recovery left a quarter second between his blows)
	if (!bDummy && (NewState == ELGFoeState::Windup || NewState == ELGFoeState::Recover) && !(Kind == ELGFoeKind::Mardun && MardunFightOn()))
	{
		const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
		// (lg.FoeAggro 2): shorter recoveries on every mode, Godslayer's wind-ups the shortest, both quicker as the
		// group thins (LGCore::Difficulty::Unleashed*)
		if (Unleashed())
		{
			const float Pace = ThinPace();
			Duration = NewState == ELGFoeState::Windup ? LGCore::Difficulty::UnleashedWindup(M, Duration, Pace) : Duration * LGCore::Difficulty::UnleashedRecover(M) * Pace;
		}
		else Duration = NewState == ELGFoeState::Windup ? LGCore::Difficulty::Windup(M, Duration) : Duration * LGCore::Difficulty::RecoverScale(M);
		// (LGCore/LGThornFight.h: the Thornwarden's every wind-up shows at least MinTell, on every mode)
		if (Kind == ELGFoeKind::Thornwarden && NewState == ELGFoeState::Windup) { Duration = FMath::Max(Duration, LGCore::ThornFight::MinTell); bThornRolled = false; }
	}
	// (LGCore/LGFoeBrain.h rules 1-3, LGFoeMind.cpp): last of all, the shortest tell, the moment it was booked for, and
	// the whole opening after it: nothing above may cut them
	if (!bDummy && NewState == ELGFoeState::Windup) Duration = MindWindup(Authored, Duration, State == ELGFoeState::Strike);
	else if (!bDummy && NewState == ELGFoeState::Recover) Duration = MindRest(Authored, Duration);
	const ELGFoeState Was = State;
	// an elite is never stun-locked: reeling for EliteMaxReel already, it shrugs the next one off and stands armoured
	// for EliteArmour (the Raincaller Captain was held in one reel for 16-19 s by a masher's string)
	if (NewState == ELGFoeState::Stagger && Unleashed() && !IsBoss() && !bDummy && Role() == LGCore::Difficulty::ERole::Elite && FrozenLeft <= 0.f)
	{
		if (ShrugLeft > 0.f) { NoteReject(TEXT("elite_reel_refused")); return; }
		if (Was != ELGFoeState::Stagger) NoteReject(FString::Printf(TEXT("elite_stagger_%.1fs"), Duration));
	}
	State = NewState;
	// (lg.FoeAggro 2): between blows a regular foe sometimes repositions, one quick step aside as its recovery ends
	if (Was == ELGFoeState::Recover && NewState == ELGFoeState::Chase && Unleashed() && !IsBoss() && !bDummy && FMath::FRand() < LGCore::Difficulty::RepositionChance)
		Shove(GetActorRightVector() * (FMath::FRand() < 0.5f ? 1.f : -1.f), LGCore::Difficulty::RepositionSpeed);
	Timer = Duration;
	if (NewState == ELGFoeState::Stagger) bPoseRefused = false; // (RestAgain may ask what this one looks like)
	if (NewState == ELGFoeState::Windup) WindupElapsed = 0.f;
	// (a fight with a pace of its own counts every wind-up, a string's too: ULGAttackTokenSubsystem::SetPace)
	if (NewState == ELGFoeState::Windup && !bDummy)
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->NoteStart(this);
	// a foe is heard: the tell as it winds up (lower and longer before a blow that cannot be blocked or a boss's
	// big one), the swing as it strikes
	if (NewState == ELGFoeState::Windup && !bDummy)
	{
		bool bBig = bHeavy || KindAttack == TEXT("grab") || KindAttack == TEXT("bash") || KindAttack == TEXT("slam") || KindAttack == TEXT("wave") || KindAttack == TEXT("thorns");
		if (Rule(LGCore::FoeBrain::Tells)) bBig = IsRedBlow(); // (the low tell is the red blow's, the high one the amber's)
		const FString Detail = FString::Printf(TEXT("%s %s %.2f"), *LookKey(), KindAttack.IsNone() ? (bHeavy ? TEXT("heavy") : TEXT("strike")) : *KindAttack.ToString(), Duration);
		LGAudio::Cause(this, TEXT("foe.windup"), GetActorLocation(), Detail);
		LGAudio::Event(this, bBig ? TEXT("foe.tell_heavy") : TEXT("foe.tell"), GetActorLocation(), 1.f, Detail);
	}
	else if (NewState == ELGFoeState::Strike && Was == ELGFoeState::Windup && !bDummy)
	{
		LGAudio::Cause(this, TEXT("foe.strike"), GetActorLocation(), LookKey());
		LGAudio::Event(this, TEXT("foe.swing"), GetActorLocation(), IsBigFoe() ? 1.f : 0.85f, LookKey());
	}
	// down and up through the Game Animation Sample's get-up capture on the driver (LGMotion.h): the body lies on
	// its back on the capture's first frame, then stands up with it (tipped the whole stiff body flat and back up)
	if (IsBoss()) return;
	if (NewState == ELGFoeState::Down && Was != ELGFoeState::Down)
	{
		if (!bHeldSlam)
			bDriverGetup = LGMotion::HoldOnDriver(this, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/AM_M_ragdoll_getup_stand_B.AM_M_ragdoll_getup_stand_B"));
		if (bDriverGetup) StopAnimMontage();
	}
	else if (NewState == ELGFoeState::Getup && bDriverGetup) Timer = LGMotion::ResumeOnDriver(this, 1.3f);
	else if (NewState != ELGFoeState::Down && NewState != ELGFoeState::Getup && bDriverGetup)
	{
		LGMotion::StopOnDriver(this, 0.3f);
		bDriverGetup = false;
	}
}

void ALGEnemy::Shove(const FVector& Dir, float SpeedMs)
{
	Knock = Dir.GetSafeNormal2D() * SpeedMs * 100.f;
}

void ALGEnemy::EnterAir(float VerticalSpeed)
{
	// loop 48: thrown, the body flails on the sample's ragdoll-flail capture (driver) instead of holding the last
	// reel or a running pose (loops 44-47: "the airborne foe is a limp near-straight ragdoll")
	if (!bAir && !IsBoss() && LGMotion::LoopOnDriver(this, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/M_ragdoll_flail_armsFirst.M_ragdoll_flail_armsFirst")))
	{
		bDriverGetup = true; // the driver owns the body until the get-up ends
		StopAnimMontage();
	}
	bAir = true;
	AirGroundedFor = 0.f;
	State = ELGFoeState::Air;
	KindAttack = NAME_None; // a launch mid-windup drops the kind attack
	bLunge = false;
	GetCharacterMovement()->GravityScale = FoeGravity / 9.8f;
	LaunchCharacter(FVector(0.f, 0.f, VerticalSpeed * 100.f), true, true);
}

// ---- a blow from Arin ----
float ALGEnemy::ReceiveHit(const FLGHit& Hit)
{
	if (IsDead()) return 0.f;
#if !UE_BUILD_SHIPPING
	if (StrikeReachCm > 0.f && (Hit.Source == ELGSource::Wall || FVector::Dist2D(Hit.From, GetActorLocation()) > StrikeReachCm))
		UE_LOG(LogLastGod, Log, TEXT("StrikeReach: source %d move %s damage %.2f distance %.1f gate %.1f"), int(Hit.Source), *Hit.MoveId.ToString(), Hit.Damage, FVector::Dist2D(Hit.From, GetActorLocation()), StrikeReachCm);
#endif
	// show-1219 r4: struck from out of reach (SetStrikeReachCm): the blade passes him by
	if (StrikeReachCm > 0.f && (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain || Hit.Source == ELGSource::Heavy)
		&& FVector::Dist2D(Hit.From, GetActorLocation()) > StrikeReachCm) { bDefended = true; return 0.f; }
	LastHitSource = Hit.Source;
	LastHitReachCm = FVector::Dist2D(Hit.From, GetActorLocation());
	// rule 6: Arin's strings, by their first three blows
	const bool bHandBlow = Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain || Hit.Source == ELGSource::Heavy;
	const bool bHeavyHand = Hit.Source == ELGSource::Heavy || Hit.bBreakPoise || Hit.Stagger == ELGStagger::Heavy;
	if (bHandBlow && Rule(LGCore::FoeBrain::Habits)) if (ULGAttackTokenSubsystem* Book = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Book->NoteMove(Hit.MoveId, bHeavyHand);
	if (bRushing && bHeavyHand) bRushStruck = true; // (rule 5: a heavy blow stops the rush)
	// 1.0.41: a foe meets a blow (TryDefend): a guard turns it, an evasion lets it pass
	const float Since = SinceStruck;
	SinceStruck = 0.f;
	// part 13: dry salt takes the blow before he can step aside or raise a shield (1 for every other foe of the game)
	float SaltK = 1.f;
	if (FLGCoast::Takes(this, Hit, SaltK)) { bDefended = false; return 0.f; }
	bDefended = TryDefend(Hit, Since);
	if (bDefended) return EvadeLeft > 0.f ? 0.f : 0.05f;
	// v2: a Rimeshell's shell (LGHammerRuntime.cpp): blades, chains and fire glance off it (no damage, no reel);
	// the hammer chips it (half damage) and cracks it, then every weapon lands whole
	float ShellK = 1.f;
	if (ShellTakes(Hit, ShellK)) return 0.f;
	const bool bChoking = MindChoke(Hit); // (rule 10: blows into the howling chest; they never drive him off)
	// 1.0.50 (LGFoeBody.cpp): spent, he is only rocked by a cut; and no blow of Arin's shortens the time he stays open
	const bool bLow = PoseLow();
	bPoseRocks = PoseTakes(Hit);
	float OpenFor = Rule(LGCore::FoeBrain::Openings) && (State == ELGFoeState::Recover || State == ELGFoeState::Stagger) ? Timer : 0.f;
	if (IsBoss() && !bChoking) NoteBossStruck(); // the no-cornering count (LGBossMovesRuntime.cpp)
	if (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain || Hit.Source == ELGSource::Heavy) ++GLanded;
	// loop 14: no body flash. The overlay's fresnel rim filled the whole body with flat orange in every contact frame
	// (three scorers read it as an untextured mannequin); sparks, the stagger and the camera punch carry the hit
	// reel away from the blow, harder for heavier reactions
	// reel away from the blow and along the swing, twisting with it: straight away from Arin is straight away from
	// the shoulder camera, where a lean is foreshortened to nothing (loop 11: "the foe never reacts")
	const FVector Away = (GetActorLocation() - Hit.From).GetSafeNormal2D();
	const FVector ArinRight = FVector::CrossProduct(FVector::UpVector, Away);
	// the reel this blow replaces, as the body shows it now (a killing blow keeps it, LGEnemy.h)
	{
		const float P = bLeanPinned ? 1.f : LeanTime < 0.05f ? LeanTime / 0.05f : FMath::Exp(-(LeanTime - 0.05f) * 2.2f);
		PrevLeanEff = LeanDeg * P;
		PrevTwistEff = TwistDeg * P;
		PrevLeanDir = LeanDir;
	}
	// loop 33's log: with Away dominant, two thirds of a 30 deg reel pointed down the camera's line and read as "upright"
	LeanDir = FMath::Abs(Hit.Side) > 0.2f ? (Away * 0.35f + ArinRight * Hit.Side * 1.4f).GetSafeNormal2D() : Away;
	// loop 29: a harder reel (was 40 / 44 / 48 and 30 twist: "the foe's hit reaction is small and late")
	LeanDeg = Hit.Stagger == ELGStagger::Flinch ? 50.f : Hit.Stagger == ELGStagger::Stagger ? 55.f : 60.f;
	TwistDeg = 40.f * Hit.Side;
	LeanTime = 0.f;
	const bool bBoss = IsBoss();
	// a 5 m body reeling 55 degrees reads as a toy; the giants rock a few degrees and their own hit effect
	// (ice shatter, bark and embers) carries the blow
	if (bBoss && IsGiant()) { LeanDeg *= 0.22f; TwistDeg *= 0.3f; }
	else if (bLow) { LeanDeg *= bPoseRocks ? 0.4f : 0.6f; TwistDeg *= 0.4f; } // (tipped 50 degrees about his feet, a man on one knee leaves the ground)
	const FVector Struck = OnHim(Hit.Contact);
	if (Look) Look->OnHit(Hit.Contact.IsZero() ? GetActorLocation() + FVector(0, 0, 100.f * GetActorScale3D().Z) : Struck, (GetActorLocation() - Hit.From).Rotation(), Hit.Source == ELGSource::Heavy || Hit.Source == ELGSource::Fire ? 1.f : 0.4f);
	// Veyr's hollow armour turns chain lashes aside unless he is recovering or staggered: dodge, then punish
	const bool bChainGuard = Kind == ELGFoeKind::Veyr && Hit.Source == ELGSource::Chain && State != ELGFoeState::Recover && State != ELGFoeState::Stagger;
	const bool bGuarded = bChainGuard || (Kind == ELGFoeKind::Veyr && IsPressing() && Hit.Source != ELGSource::Fire && !Hit.bBreakPoise);
	float Amount = Hit.Damage * ShellK;
	Amount *= SaltK;
	if (bGuarded) Amount = FMath::RoundToFloat(Amount * (bChainGuard ? LGCore::VeyrFight::ChainTakes(VeyrState.Phase, VeyrFair(this)) : 0.6f));
	Amount = ScaleIncoming(Hit, Amount);
	// nothing lands while Veyr turns, and no blow carries him past the next phase (each turn is seen)
	if (Kind == ELGFoeKind::Veyr && VeyrPhased()) Amount = LGCore::VeyrFight::ClampDamage(VeyrState, Health->GetHealth(), Health->GetMaxHealth(), Amount);
	// in his third phase the blows stop at a tenth: the hammer finisher ends him (LGHammerRuntime.cpp)
	Amount = FinisherFloor(Amount);
	Health->ApplyDamage(Amount);
	// the blow shows on the body by what it is (red, darker red, ichor, stone dust, ice: LGCore/LGBlood);
	// a guarded or evaded blow returned above with sparks only
	if (Amount > 0.f)
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
			FX->SpawnHit(StaticEnum<ELGFoeKind>()->GetNameStringByValue(static_cast<int64>(Kind)), this,
				Hit.Contact.IsZero() ? GetActorLocation() + FVector(0, 0, 60.f * GetActorScale3D().Z) : Struck,
				GetActorLocation() - Hit.From, Amount / FMath::Max(1.f, Health->GetMaxHealth()), GetActorScale3D().Z);
	// light pressure cannot cancel Veyr's telegraph; fire interrupts; a heavy blow breaks his poise outside the strike
	// round 35: Veyr's fire interrupt shares his poise (fire every second stun-locked him: the bot's boss runs took one hit in
	// 40 s), so after a stagger he comes on through blows and fire for a while and must be dodged
	// 1.0.40 (lg.FoeAggro): on every difficulty a boss shares the fire interrupt with his poise (FIRE spam on Story held a
	// boss to 3-5 attacks a minute in the bot's fights); after a stagger he comes on through blows and fire for a while
	bool bInterrupted = !bBoss || (Hit.Source == ELGSource::Fire && ((!VeyrHard(this) && !Aggro()) || PoiseTimer <= 0.f)) || (Hit.bBreakPoise && PoiseTimer <= 0.f && State != ELGFoeState::Strike);
	// (COMBAT-DEPTH-REPORT 4.1): a regular foe's poise. While it holds, a wind-up or strike carries through the
	// blows (a white glint and an armoured clank say so) and outside an attack a light blow only makes it flinch; 6 light
	// blows or 2 heavies break it: 1.6 s staggered and open, then full again (mashing cannot hold it at 0)
	bool bPoiseBroke = false, bPoiseRule = false;
	if (!bBoss && HasPoise() && !IsDead())
	{
		using B = LGCore::Poise::EBlow;
		bPoiseRule = true;
		const FString PId = Hit.MoveId.ToString();
		const bool bPowerBlow = PId == TEXT("EM") || PId == TEXT("ER") || PId == TEXT("EP") || PId == TEXT("fury") || Hit.Source == ELGSource::Wall;
		const B Blow = bPowerBlow ? B::Power : Hit.Source == ELGSource::Fire ? B::Surge
			: (Hit.Source == ELGSource::Heavy || Hit.Stagger == ELGStagger::Heavy || Hit.Stagger == ELGStagger::Knockdown || Hit.Stagger == ELGStagger::Launch) ? B::Heavy : B::Light;
		if (Kind == ELGFoeKind::Shieldbearer && !bShield && PoiseState.Max > LGCore::Poise::MaxFor(LGCore::Poise::EArch::ShieldbearerBare))
		{
			PoiseState.Max = LGCore::Poise::MaxFor(LGCore::Poise::EArch::ShieldbearerBare);
			PoiseState.Value = FMath::Min(PoiseState.Value, PoiseState.Max);
		}
		const bool bWasBroken = PoiseState.IsBroken();
		const bool bAttacking = State == ELGFoeState::Windup || State == ELGFoeState::Strike;
		bPoiseBroke = PoiseState.Apply(Blow);
		// A charging Drumback floors even a guard mid-lunge. A normal wall
		// bounce still uses the regular interruption rules.
		const bool bTrample = GuardMount.IsValid() && Hit.Source == ELGSource::Wall && Hit.bBreakPoise;
		bInterrupted = bTrample || LGCore::Poise::Interrupts(Blow, bPoiseBroke, bWasBroken, bAttacking, bAir);
		if (!bInterrupted && bAttacking)
		{
			++Clanks;
			const FVector At = Hit.Contact.IsZero() ? GetActorLocation() + FVector(0, 0, 110.f) : Hit.Contact;
			if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("hit"), At, FRotator::ZeroRotator, 0.25f, 0.5f);
			LGAudio::Event(this, TEXT("block"), At, 1.f, TEXT("poise holds"));
		}
		if (bPoiseBroke) { bPoseRocks = false; LGAudio::Event(this, TEXT("guard_break"), GetActorLocation(), 0.9f, TEXT("poise broken")); }
	}
	// (lg.FoeAggro 2): an elite (the captain-sized foes) is armoured against light blows like a boss: it flinches and
	// keeps fighting until a heavy, fire, a power move or its broken poise stops it (not on Story: the casual bot died
	// 4 times to the ch11 captains on aggro2 against 0 on aggro1, gs/runs/fc2)
	const bool bElite = Unleashed() && !bBoss && Role() == LGCore::Difficulty::ERole::Elite && ULGSaveSubsystem::Difficulty(this) != LGCore::Difficulty::EMode::Story;
	{
		const FString EId = Hit.MoveId.ToString();
		const bool bPowerHit = EId == TEXT("EM") || EId == TEXT("ER") || EId == TEXT("EP") || EId == TEXT("fury") || Hit.Source == ELGSource::Wall;
		// (and, reeled once, it stands through everything but a power move for EliteArmour seconds)
		if (bElite && !bPowerHit && (PoiseTimer > 0.f || (!bPoiseBroke && (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain) && !Hit.bBreakPoise)))
		{
			bPoiseRule = true;
			bInterrupted = false;
		}
		else if (bElite && bInterrupted) { PoiseTimer = LGCore::Difficulty::EliteArmour; NoteReject(FString::Printf(TEXT("elite_reel_hit_%s_src%d"), *EId, static_cast<int32>(Hit.Source))); }
	}
	const FVector Dir = (GetActorLocation() - Hit.From).GetSafeNormal2D();
	// power hits, heavy blows and the Fury burst open small foes to a grab and fill a giant's Break gauge
	if (!IsDead())
	{
		const FString Id = Hit.MoveId.ToString();
		const bool bPower = Id == TEXT("EM") || Id == TEXT("ER") || Id == TEXT("EP");
		const bool bHeavyBlow = Hit.Stagger == ELGStagger::Heavy || Hit.Stagger == ELGStagger::Knockdown || Hit.Stagger == ELGStagger::Launch;
		if (IsBigFoe()) AddBreak(bPower ? 25.f : Id == TEXT("fury") ? 40.f : bHeavyBlow ? 10.f : 0.f);
		else if ((bPower || Hit.Source == ELGSource::Wall || (!bAir && (Hit.Stagger == ELGStagger::Heavy || Hit.Stagger == ELGStagger::Knockdown))) && (!bPoiseRule || bInterrupted)) SetOpen(2.f);
		if (bPoiseBroke) SetOpen(LGCore::Poise::BreakStagger);
	}
	if (Rule(LGCore::FoeBrain::Openings) && State == ELGFoeState::Stagger) OpenFor = FMath::Max(OpenFor, Timer); // (this blow filled his gauge)
	if (IsDead()) Die(Hit, Dir);
	else if (bPoiseRule && !bInterrupted) Shove(Dir, 0.8f); // (it flinches, the lean above shows the blow, and it keeps coming)
	else if (Hit.bReact)
	{
		React(Hit, bInterrupted, Dir);
		if (bPoiseBroke && State == ELGFoeState::Stagger) SetState(ELGFoeState::Stagger, FMath::Max(Timer, LGCore::Poise::BreakStagger));
	}
	else if (bInterrupted)
	{
		SetState(ELGFoeState::Stagger, bBoss ? 0.42f : 0.56f);
		PoiseTimer = 1.9f;
	}
	if (bPoiseBroke && !Hit.bReact && State == ELGFoeState::Stagger) SetState(ELGFoeState::Stagger, LGCore::Poise::BreakStagger);
	// rule 6: his guard was up for the string he knows, and a heavy blow broke it
	if (MyHabit == LGCore::FoeBrain::EHabit::SameString && bHeavyHand && !IsDead() && !bAir)
	{
		MyHabit = LGCore::FoeBrain::EHabit::None;
		if (ULGAttackTokenSubsystem* Book = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Book->Habit.AnswerBeaten();
		SetState(ELGFoeState::Stagger, LGCore::FoeBrain::GuardBreakOpen);
		bPoseRocks = GuardBroke(); // (his guard is knocked aside; a body without a clip for it reels)
	}
	if (bInterrupted && !Hit.bReact && !(bBoss && bLow)) Shove(Dir, Hit.Source == ELGSource::Fire || Hit.Source == ELGSource::Heavy ? 4.6f : Hit.Source == ELGSource::Chain ? 2.4f : 3.f);
	// a blow swinging across the body throws it to that side (Hit.Side: -1 toward Arin's left .. +1 his right)
	const FName Reel = Hit.Side > 0.45f ? FName(TEXT("Foe_Hit_Right")) : Hit.Side < -0.45f ? FName(TEXT("Foe_Hit_Left")) : FName(TEXT("Foe_Hit"));
	// loop 20: the reel plays at least 0.7 s (at 0.5 the foe "snapped back to idle by t+0.4 s")
	// (and no longer over a pose: he sinks back into it for what is left)
	const bool bReels = !IsDead() && !bAir && State == ELGFoeState::Stagger;
	if (bReels) Timer = FMath::Max(Timer, OpenFor);
	const float ReelS = PosePlay.bOn ? 0.7f : FMath::Clamp(Timer, 0.7f, 1.0f);
	if (bReels && !bPoseRocks && LGAnim::Play(this, Reel, ReelS) <= 0.f) LGAnim::Play(this, TEXT("Foe_Hit"), ReelS); // >= 0.5 s: the reel must outlast the next frame of a 0.1 s strip (loop 32)

	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const bool bKilling = IsDead() && Tokens && Tokens->CountAlive() == 0;
	if (bKilling)
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->SlowMotion(0.25f, 0.55f);
	return bKilling ? 0.11f : bGuarded ? 0.05f : Hit.HitStop;
}

// foe reactions (spec section 9): launch, juggle, knockdown, stagger by weight, a shove along the blow
void ALGEnemy::React(const FLGHit& Hit, bool bInterrupted, const FVector& Dir)
{
	float Push = Hit.Push;
	if (IsBoss())
	{
		// Veyr is too heavy to launch or throw down: launchers and sweeps stagger him when they break his poise
		if (bInterrupted)
		{
			SetState(ELGFoeState::Stagger, (Hit.Stagger == ELGStagger::Heavy || Hit.Stagger == ELGStagger::Knockdown || Hit.Stagger == ELGStagger::Launch) ? 0.6f : 0.42f);
			PoiseTimer = LGCore::VeyrTuningFor(Phase, VeyrHard(this)).PoiseAfterStagger;
		}
		Push *= PoseLow() ? 0.f : 0.3f; // (he hangs on his weapon: pushed, he would slide on his knees)
	}
	else if (bAir)
	{
		// a juggle: every air hit lifts the foe again, a little less each time
		float Vz = GetVelocity().Z / 100.f;
		if (Hit.Stagger == ELGStagger::Knockdown && Hit.MoveId == FName(TEXT("AK"))) bSpiked = true;
		Vz = Hit.Stagger == ELGStagger::Knockdown ? -9.f : FMath::Max(Vz, (Hit.Lift > 0.f ? Hit.Lift : Hit.Stagger == ELGStagger::Launch ? Hit.Launch : 3.f) * FMath::Pow(JuggleDecay, static_cast<float>(Juggle)));
		// an air blow also lifts the foe back up to Arin's height, so the next swing of the string meets it
		if (const ALGCharacter* A = Arin())
		{
			const float Below = (A->GetActorLocation().Z + 20.f - GetActorLocation().Z) / 100.f;
			if (Hit.bAir && Hit.Stagger != ELGStagger::Knockdown && Below > 0.f) Vz = FMath::Max(Vz, FMath::Min(7.f, FMath::Sqrt(2.f * FoeGravity * Below)));
			// release AIR-02: a foe well above Arin stops climbing away from the string (Arin no longer rises after it)
			if (Hit.bAir && Hit.Stagger != ELGStagger::Knockdown && Below < -0.5f) Vz = FMath::Min(Vz, 1.5f);
			if (Hit.bAir)
			{
				// (release: along the string's aim, not the body's facing: mid-spin, Spiral Lash parked the foe behind Arin
				// and the Starfall that followed missed it)
				const float AimYaw = A->GetCombo() && A->GetCombo()->IsAttacking() ? A->GetCombo()->GetAimYaw() : A->GetActorRotation().Yaw;
				Magnet = A->GetActorLocation() + FRotator(0.f, AimYaw, 0.f).Vector() * 160.f;
				MagnetLeft = 0.18f;
			}
		}
		LaunchCharacter(FVector(0.f, 0.f, Vz * 100.f), false, true);
		++Juggle;
		State = ELGFoeState::Air;
		Push *= 0.4f;
	}
	else if (Hit.Stagger == ELGStagger::Launch)
	{
		Juggle = 0;
		// release AIR-01: the air lights have Stagger=Launch with Launch=0; a zero launch never set the body falling,
		// so it stayed in the Air state (no AI, no landing) until struck again. Pop it off the ground instead.
		EnterAir(Hit.Launch > 0.f ? Hit.Launch : FMath::Max(Hit.Lift, 3.f));
		Push *= 0.2f;
	}
	else if (Hit.Stagger == ELGStagger::Knockdown && State != ELGFoeState::Down && State != ELGFoeState::Getup)
	{
		Juggle = 0;
		EnterAir(3.2f);
	}
	else if (State == ELGFoeState::Down || State == ELGFoeState::Getup)
	{
		// struck on the ground: it stays down a little longer and slides less
		SetState(ELGFoeState::Down, FMath::Max(Timer, 0.5f));
		Push *= 0.5f;
	}
	else
	{
		SetState(ELGFoeState::Stagger, StaggerTime(Hit.Stagger));
		PoiseTimer = 1.9f;
		ComboLeft = 0;
		KindAttack = NAME_None; // release F13
		bLunge = false;
		if (!bPoseRocks) StopAnimMontage();
	}
	if (Push > 0.f) Shove(Dir, Push * 12.f);
	else if (!IsBoss() && !bAir) Shove(Dir, 2.4f);
}

void ALGEnemy::DieUnstruck(const TCHAR* MoveId)
{
	if (IsDead() || !Health) return;
	// (his health goes first: a body is dead by it, IsDead; no blow, so no push, no hit-stop and no blood)
	FLGHit Hit;
	Hit.MoveId = MoveId;
	Hit.From = GetActorLocation() + GetActorForwardVector() * 100.f;
	Health->SetFloor(0.f);
	Health->ApplyDamage(Health->GetHealth() + 1.f);
	Die(Hit, -GetActorForwardVector());
}

void ALGEnemy::FallWithBoss()
{
	if (IsDead()) return;
	DieUnstruck(TEXT("boss_fell"));
	UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s (%s) falls with the boss"), *GetName(), *LookKey());
}

void ALGEnemy::CountAsBeaten() { DieUnstruck(TEXT("out_of_reach")); }

bool ALGEnemy::ComeBackAt(const FVector& To)
{
	if (IsDead()) return false;
	const ALGCharacter* A = Arin();
	const FRotator Face(0.f, A ? (A->GetActorLocation() - To).Rotation().Yaw : GetActorRotation().Yaw, 0.f);
	ForgetFall();
	if (!LGSolid::Place(this, To, &Face, 60.f)) return false;
	GetCharacterMovement()->StopMovementImmediately();
	State = ELGFoeState::Chase;
	Timer = 0.f;
	KindAttack = NAME_None;
	bLunge = false;
	NetMissed = 0;
	RiseFromBelow(1.f);
	return true;
}

// ---- a fall into a chasm (LGCore/LGFoeFall.h) ----
static TAutoConsoleVariable<int32> CVarFoeFall(TEXT("lg.FoeFall"), 1, TEXT("1.0.50: a foe who falls into the depth (12 m under the ground he left, or landed 4 m or more under it) dies of it, and Arin's fight counts him (0: as before, he stands down there unhurt and the fight never ends)"));

LGCore::FoeFall::EFoot ALGEnemy::Foot() const
{
	using LGCore::FoeFall::EFoot;
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (State == ELGFoeState::Held || RiseLeft > 0.f) return EFoot::Carried;
	if (Move->IsFalling()) return EFoot::Air;
	return Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor() ? EFoot::Ground : EFoot::Carried;
}

// whose fall is a death: a boss's and a headliner's never (their own scenes follow them), nor a dummy's, nor one's in Arin's hands
bool ALGEnemy::FallsCount() const { return CVarFoeFall.GetValueOnGameThread() != 0 && !HoldsForScene() && !bDummy && State != ELGFoeState::Held; }

bool ALGEnemy::WatchFall(float Dt)
{
	using LGCore::FoeFall::EFoot;
	if (IsDead()) return false;
	const EFoot Now = Foot();
	const double Feet = GetFeetZ() / 100.0;
	FallWatch.See(Now, Feet, GetVelocity().Z / 100.0, Dt);
	if (!bHome && Now == EFoot::Ground) { bHome = true; Home = GetActorLocation(); }
	if (!FallsCount()) { FallDoom = -1.f; return false; }
	if (FallDoom >= 0.f)
	{
		if ((FallDoom -= Dt) > 0.f) return false;
		DieOfFall(TEXT("landed"));
		return true;
	}
	if (Now == EFoot::Ground) FallEdge = GetActorLocation();
	if (!FallWatch.Gone(Now, Feet)) return false;
	FallUnder = static_cast<float>(FallWatch.UnderM(Feet));
	DieOfFall(TEXT("in the air"));
	return true;
}

void ALGEnemy::DieOfFall(const TCHAR* How)
{
	FallDoom = -1.f;
	bFallDeath = true;
	if (!bAir && GetCharacterMovement()->IsFalling())
	{
		// (he ran or was pushed off the edge: from here on his body falls as a thrown one does, until it lands)
		bAir = true;
		AirGroundedFor = 0.f;
		State = ELGFoeState::Air;
		KindAttack = NAME_None;
		bLunge = false;
	}
	UE_LOG(LogLastGod, Log, TEXT("LGFall: %s (%s) fell to his death, %.1f m under the ground he left (%s; he stood at %s, now %s)"), *GetName(), *LookKey(), FallUnder, How, *FallEdge.ToCompactString(), *GetActorLocation().ToCompactString());
	DieUnstruck(TEXT("fell"));
}

void ALGEnemy::Die(const FLGHit& Hit, const FVector& Dir)
{
	if (LGCoastFoe::Yields(this, Hit)) return; // (part 13: nobody dies on that coast)
#if !UE_BUILD_SHIPPING
	{
		static const TCHAR* States[] = { TEXT("Idle"), TEXT("Chase"), TEXT("Windup"), TEXT("Strike"), TEXT("Recover"), TEXT("Stagger"), TEXT("Air"), TEXT("Down"), TEXT("Getup"), TEXT("Finished"), TEXT("Dead"), TEXT("Held") };
		static const TCHAR* Staggers[] = { TEXT("flinch"), TEXT("stagger"), TEXT("heavy"), TEXT("knockdown"), TEXT("launch") };
		static const TCHAR* Sources[] = { TEXT("chain"), TEXT("sword"), TEXT("heavy"), TEXT("fire"), TEXT("wall") };
		const ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>();
		const ALGCharacter* Hero = Arin();
		CorpseHow = FString::Printf(TEXT("%s by %s (%s, %s, side %.2f) from %s%s%s%s%s"), *LookKey(), *Hit.MoveId.ToString(), Sources[FMath::Min<int32>(static_cast<int32>(Hit.Source), 4)],
			Staggers[FMath::Min<int32>(static_cast<int32>(Hit.Stagger), 4)], Hit.Side, States[FMath::Min<int32>(static_cast<int32>(State), 11)], bAir ? TEXT(", airborne") : TEXT(""),
			bDriverGetup ? TEXT(", driver owns body") : TEXT(""), Stop && Stop->IsFrozen(this) ? TEXT(", in hit-stop") : TEXT(""), Hero && Hero->IsCinematic() ? TEXT(", in a cutscene") : TEXT(""));
	}
#endif
	if (IsBoss()) { if (InBossMove()) EndBossMove(); CustomTimeDilation = 1.f; LogBossSummary(TEXT("death")); }
	if (MardunDive.Active()) { MardunDive.Step = LGCore::MardunFight::EDive::Done; if (bMardunMeshBase) GetMesh()->SetRelativeLocation(MardunMeshBase); ShowBossRing(FVector::ZeroVector, 0.f, 0.f); }
	if (IsBoss() || IsGiant()) LogMardunSummary(TEXT("death"));
	const ELGFoeState Was = State;
	const bool bPosedLow = PoseLow(), bPosed = PosePlay.bOn; // (killed on his knees he falls from there, a boss too: a death clip would stand him up first. bPosed: or reeling out of it)
	bDiedHeld = Was == ELGFoeState::Held;
	State = ELGFoeState::Dead;
	// its death, and the body's fall once it is down (on the ground already: now; in the air: on landing)
	LGAudio::Cause(this, TEXT("foe.death"), GetActorLocation(), LookKey());
	LGAudio::Event(this, TEXT("foe.death"), GetActorLocation(), IsBigFoe() ? 1.f : 0.9f, LookKey());
	if (!bAir)
	{
		LGAudio::Cause(this, TEXT("foe.landed"), GetActorLocation(), TEXT("dies standing"));
		LGAudio::Event(this, TEXT("foe.bodyfall"), GetActorLocation(), IsBigFoe() ? 1.f : 0.85f, TEXT("dies standing"));
	}
	// a body that dies hidden comes up to die where it is seen (r5: a heavy's shockwave killed Mardun while he was
	// sunk under the ice, so he died unseen and his last speech played over empty ice)
	if (LGUE3::R6On() && IsHidden())
	{
		SubmergeLeft = 0.f;
		SetActorHiddenInGame(false);
	}
	if (Look) Look->Extinguish();
	DeathTime = 0.f;
	// a foe killed where it lies (knocked down, or partway up from it:
	// the chain's lashes, the heavies and the stomp all land on downed foes) stays on the ground. Before, every kill
	// played a death clip that starts standing: the body sprang upright from the snow in 0.1-0.3 s, stood for about a
	// second, fell again and was then tipped as "still upright" (the chapter bot's corpse watch: lying 0.16 m, standing
	// 1.16-1.59 m at +0.3-1.2 s). Lying = the driver holds the get-up capture (Down / Getup) or the body is already low.
	const float Upright = FMath::Max(UprightTop, 120.f * GetActorScale3D().Z);
	CorpseFixLevel = CVarCorpseFix.GetValueOnGameThread();
	const bool bFix = CorpseFixLevel != 0, bFix2 = CorpseFixLevel >= 2;
	const float PreTop = BoneTopAboveFeet();
	KillTop = CoreTopAboveFeet();
	// on the ground = not juggled or flung; a hooked, hauled body reads "falling" for a moment over the snow while
	// its feet are still on it (r4 then gave a body bent to 0.23 m its standing death clip)
	bool bGrounded = !bAir && !GetCharacterMovement()->IsFalling();
	if (bFix2 && !bAir && !bGrounded)
	{
		FHitResult GroundHit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGDieGround), false, this);
		const FVector F(GetActorLocation().X, GetActorLocation().Y, GetFeetZ());
		bGrounded = GetWorld()->LineTraceSingleByChannel(GroundHit, F + FVector(0, 0, 30.f), F - FVector(0, 0, 60.f), ECC_WorldStatic, Q);
	}
	const float GetupAt = bDriverGetup && Was == ELGFoeState::Getup ? LGMotion::DriverMontagePosition(this) : -1.f;
	bool bDriverLying = bDriverGetup && (Was == ELGFoeState::Down || Was == ELGFoeState::Getup);
	if (bFix2 && Was == ELGFoeState::Getup) bDriverLying = bDriverGetup && GetupAt >= 0.f;
	// (on the ground only: a body still falling, juggled or flung, is not lying, however flat its pose)
	bCorpseLying = bFix && (bFix2 ? bGrounded : (!bAir && !GetCharacterMovement()->IsFalling())) && (bDriverLying || PreTop < (bFix2 ? 0.5f : 0.45f) * Upright);
	// lying is a body still near the snow (under 35% of its height); one partway up a get-up topples from where it is
	// (the capture run back from where the blow found it went through higher poses first: +0.4 to +0.6 m in the QA, and
	// a long frame had already carried it further up before the blow)
	if (bFix2 && (!IsBoss() || bPosedLow) && bCorpseLying && (bPosed || PreTop >= 0.35f * Upright)) bCorpseLying = false; // (on his knees is not lying, however low)
	// UE-1: a body with no get-up capture (rolled flat and back up whole, Lie) killed while still part-way over rolls back
	// down flat (a topple about another axis took a Hunter killed at 0.6 m up through standing, 1.77 m, in the QA)
	bLieBack = bFix2 && bGrounded && !bDriverGetup && Lie > 0.05f;
	if (bLieBack) bCorpseLying = true;
	// killed by the hammer finisher's last blow (EndFinisherV3), he lies where it threw him, in the finisher's held
	// last frame: a lying body that keeps that pose. Before, Veyr's bones read too high for "lying", the held clip was
	// stopped and his standing pose sprang him up to 3.53 m at +0.28 s before he was tipped down again at +0.8 s (the corpse
	// watch's ROSE, Veyr by HMS, capture)
	const bool bFinisherPose = bFix2 && bDiesInFinisherPose;
	if (bFinisherPose) bCorpseLying = true;
	// bent low or reeling from the blow before, not lying: it topples on over from that pose (a standing death
	// clip would first stand it back up); a killing launcher or knockdown still throws it
	const bool bThrows = Hit.Stagger == ELGStagger::Launch || Hit.Stagger == ELGStagger::Knockdown;
	// (under 90% of its height: a standing death clip starts upright and stood a crouched body back up first, 26-35 cm in
	// the QA, more from a get-up's last frames)
	const float ToppleUnder = Was == ELGFoeState::Getup ? 0.92f : 0.9f;
	// (nothing throws a boss: on his knees he goes over from there under a heavy last blow too; his death clip begins with him standing.
	// And on his knees he is by his head, whatever he does with his hands: Mardun's hangs at 0.89 of his height)
	bool bToppleNow = bFix2 && !bCorpseLying && bGrounded && (!bThrows || IsBoss()) && (!IsBoss() || bPosedLow) && !bDiedHeld && (PreTop < ToppleUnder * Upright || (bPosedLow && KillTop < 0.95f * Upright) || PrevLeanEff > 20.f || bDriverLying);
	// (a montage on the body itself would cover the driver's pose: a lying body keeps what it shows now; a toppling one
	// keeps its pose frozen)
	if (!bCorpseLying && !bToppleNow) StopAnimMontage();
	// a killing launch or knockdown still throws the body (not one already lying in the snow)
	if (!IsBoss() && !bAir && !bCorpseLying && bThrows) EnterAir(Hit.Launch > 0.f ? Hit.Launch : 4.f);
	if (Hit.Push > 0.f) Shove(Dir, Hit.Push * (bCorpseLying || bToppleNow ? 4.f : 12.f));
	// the fall follows the blow
	const FName Fall = Hit.Side > 0.45f ? FName(TEXT("Foe_Death_Right")) : Hit.Side < -0.45f ? FName(TEXT("Foe_Death_Left")) : FName(TEXT("Foe_Death"));
	// the clip holds its last frame for good (the montages blended back to standing a moment later)
	StandTop = FMath::Max(BoneTopAboveFeet(), Upright);
	CorpseThreshold = FMath::Max(60.f, 0.36f * StandTop);
	CorpseRewind = 0.f;
	if (bCorpseLying)
	{
		// no death clip: the driver's get-up capture goes back to its first frame (on its back in the snow) and stays
		// there; a body partway up sinks back down over 0.3 s; then both meshes stop animating for good
		DeathClip = 0.f;
		float At = bDriverGetup && !(bFix2 && (!IsBoss() || bLieBack || bFinisherPose || bPosedLow)) ? LGMotion::PauseOnDriver(this) : -1.f;
		if (bFix2 && (!IsBoss() || bLieBack || bFinisherPose || bPosedLow))
		{
			// it stays as it lies, from this frame: no capture run back, and no lying frame held again under a get-up
			// that was letting go (a new hold weighs nothing for its first frame: the standing base pose showed, 1.1 m up)
			FreezeCorpsePose();
			At = 0.f;
			bDriverGetup = true;
			// in the finisher's pose his body is never posed again (the frame shown now stays): an arm it left
			// raised falls from the next frame (TickArmFall)
			if (bFinisherPose && CVarCorpseArmFall.GetValueOnGameThread() != 0 && GetMesh())
			{
				GetMesh()->bNoSkeletonUpdate = true;
				ArmFallT = 0.f;
				bArmFallPlanned = false;
			}
		}
		// (lying, but the get-up hold already let go, a stagger easing it back up: hold the lying frame again)
		if (!bDriverGetup && LGMotion::HoldOnDriver(this, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Ragdoll/AM_M_ragdoll_getup_stand_B.AM_M_ragdoll_getup_stand_B")))
		{
			bDriverGetup = true;
			At = 0.f;
		}
		if (At > 0.02f)
		{
			// (a body further up sinks back over longer, up to 0.8 s)
			CorpseRewindDur = bFix2 ? FMath::Clamp(0.3f + 0.15f * At, 0.3f, 0.8f) : 0.3f;
			CorpseRewind = CorpseRewindDur;
			CorpseRewindFrom = At;
		}
		else if (!bFix2 || IsBoss()) bCorpseFreezeNext = true; // (one more evaluation of the held frame, then still)
	}
	if (bToppleNow) { DeathClip = 0.f; StartTopple(Dir, bPosed); }
	else if (!bCorpseLying)
	{
		// killed standing as a get-up finishes: the capture lets go of the body for its death clip
		if (bFix2 && bDriverGetup && !bAir) { LGMotion::StopOnDriver(this, 0.15f); bDriverGetup = false; }
		// (a body that lies until its fight takes it falls on its own get-up clip run backwards, which ends flat: the
		// knight's MM_Death_Left_01 ends kneeling, and the guarantee below froze that and tipped it onto his head)
		DeathClip = bBodyLies && !LieClip.IsNone() && !bAir ? LGAnim::PlayDeathBack(this, LieClip, LGCore::FoeFinish::LieFallS) : 0.f;
		bLieClipOn = DeathClip > 0.f;
		if (!bLieClipOn) DeathClip = LGAnim::PlayDeath(this, bAir ? FName(TEXT("Foe_Death")) : Fall, 1.6f, bFix);
	}
	// the killing blow's procedural reel (55-60 degrees away, settling back over ~1 s) no longer runs on a
	// corpse: it threw the body back while its death clip was still upright, then sprang it up again as it settled
	// (the deaths QA: raiders down to 0.97 m at +0.3 s, back up to 1.57 m at +1.2 s, the Shieldbearer standing at +2 s)
	// (a toppling body keeps the reel it had, StartTopple)
	if (bFix && !bToppleNow) { LeanTime = 9.f; LeanDeg = TwistDeg = 0.f; bLeanPinned = false; }
	bCorpseFix = bFix;
#if !UE_BUILD_SHIPPING
	CorpseHow += FString::Printf(TEXT(", %s"), bCorpseLying ? TEXT("lying: no clip") : bToppleNow ? *FString::Printf(TEXT("toppled from %.2f m (reel %.0f deg)"), PreTop / 100.f, PrevLeanEff)
		: *FString::Printf(TEXT("clip %s"), *LGAnim::LastDeathClip(this)));
#endif
	bCorpseChecked = bCorpseTips = bCorpseGone = false;
	CorpseTip = 0.f;
	// Veyr's and the Thornwarden's clips end upright (tipped 1.4-1.6 s later, after standing through them)
	bCorpseTipsEarly = DeathClip > 0.f && !bLieClipOn && LGAnim::DeathEndsUpright(this);
	bCorpseHeroBody = LGAnim::HasHeroBody(this);
	AirGroundedFor = 0.f;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// the fallen give up what they carried: heartwood, rage and frost-sap orbs
	if (ULGProgressSubsystem* P = bNoOrbs ? nullptr : GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		FVector At = GetActorLocation();
		// (fallen into a chasm, he leaves them at the edge, a step back from it: Arin's to take, not lights in the depth)
		if (bFallDeath)
		{
			float X = 0.f, Y = 0.f;
			LGCore::Fall::BackFromEdge(static_cast<float>(FallEdge.X) / 100.f, static_cast<float>(FallEdge.Y) / 100.f, static_cast<float>(At.X) / 100.f, static_cast<float>(At.Y) / 100.f, X, Y);
			At = FVector(X * 100.f, Y * 100.f, FallEdge.Z);
		}
		if (Kind == ELGFoeKind::Veyr) P->SpawnOrbs(At, 4, 3, 10, 5);
		else if (Kind == ELGFoeKind::Hunter) P->SpawnOrbs(At, 2, 2, 6, 4);
		else P->SpawnOrbs(At, bNoHeart ? 0 : 1, 1, 3, 3);
	}
	if (ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>()) Mode->OnFoeKilled(this);
}

// the body's own bones (not ik_/root/weapon/virtual bones, which a death clip leaves where the bind pose had them)
static bool IsBodyBone(const FName& N)
{
	const FString S = N.ToString().ToLower();
	if (S.StartsWith(TEXT("ik")) || S.StartsWith(TEXT("vb")) || S.Contains(TEXT("weapon")) || S.Contains(TEXT("attach")) || S.Contains(TEXT("twist"))) return false;
	for (const TCHAR* K : { TEXT("pelvis"), TEXT("spine"), TEXT("neck"), TEXT("head"), TEXT("clavicle"), TEXT("upperarm"), TEXT("lowerarm"), TEXT("hand"), TEXT("thigh"), TEXT("calf"), TEXT("foot") })
		if (S.Contains(K)) return true;
	return false;
}

static void BodyBoneSpan(const USkeletalMeshComponent* M, float& Low, float& Top)
{
	Low = 1e9f; Top = -1e9f;
	for (int32 B = 0; M && B < M->GetNumBones(); ++B)
	{
		const FName N = M->GetBoneName(B);
		if (!IsBodyBone(N)) continue;
		const float Z = static_cast<float>(M->GetBoneLocation(N).Z);
		Low = FMath::Min(Low, Z); Top = FMath::Max(Top, Z);
	}
}

float ALGEnemy::BoneTopAboveFeet() const
{
	float Low, Top;
	BodyBoneSpan(GetMesh(), Low, Top);
	return Top > -1e8f ? Top - GetFeetZ() : 0.f;
}

bool ALGEnemy::ChooseTipSign()
{
	// a body still upright after its clip goes over the way that lowers it. The tip always rolled one way: a
	// body its clip had left bent over the other way was swung back upright by it (the deaths QA: a Drowned at 1.2 m
	// rose to 2.5 m as it "tipped"). Try both at full lie and keep the lower.
	// (of the ways that bury no bone under the feet, LGCore::FoeFinish::TipSign: the lower way of a body already
	// on its side was head first 2.53 m under the Drumback's yard floor)
	TipSign = 1;
	if (!bCorpseFix) return true;
	const float Was = Lie;
	float Top[2] = { 0.f, 0.f }, Low[2] = { 0.f, 0.f };
	for (int32 I = 0; I < 2; ++I)
	{
		TipSign = I == 0 ? 1 : -1;
		Lie = 1.f;
		ApplyBodyRotation();
		float L, T;
		BodyBoneSpan(GetMesh(), L, T);
		const float Feet = GetFeetZ();
		Top[I] = T > -1e8f ? T - Feet : 0.f;
		Low[I] = L < 1e8f ? L - Feet : 0.f;
	}
	const int Pick = LGCore::FoeFinish::TipSign(Top[0], Low[0], Top[1], Low[1]);
	TipSign = Pick != 0 ? Pick : Low[1] > Low[0] ? -1 : 1;
	Lie = Was;
	ApplyBodyRotation();
	if (Pick == 0) UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s corpse: no tip, either way buries it (lowest bone %.0f / %.0f cm under its feet)"), *GetName(), -Low[0], -Low[1]);
	return Pick != 0;
}

void ALGEnemy::FreezeCorpsePose()
{
	// nothing animates a lying corpse again (its AnimBP's locomotion, foot IK or the driver's motion matching
	// under the held frame could otherwise lift it)
	if (USkeletalMeshComponent* Body = GetMesh()) Body->bPauseAnims = true;
	if (BodyDriver) { BodyDriver->bPauseAnims = true; BodyDriver->SetComponentTickEnabled(false); }
	// (and their montages stop where they are now: frozen in the frame of the kill, a get-up still ran on through
	// that frame's update, 0.22 s of capture in a long frame, and stood a toppling Hunter up to 1.5 m in the QA)
	// (and a montage still playing goes back by this frame's step: its position has already moved on in this frame's update
	// while the bones the body shows are still last frame's; frozen there, a get-up killed in a long frame came up 0.4 m)
	if (CorpseFixLevel >= 2)
	{
		const float Step = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
		auto Hold = [Step](UAnimInstance* A)
		{
			if (!A) return;
			if (FAnimMontageInstance* M = A->GetActiveMontageInstance(); M && M->IsPlaying() && M->Montage)
				A->Montage_SetPosition(M->Montage, FMath::Max(0.f, M->GetPosition() - M->GetPlayRate() * Step));
			A->Montage_Pause(nullptr);
		};
		Hold(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr);
		Hold(BodyDriver && BodyDriver->GetSkeletalMeshAsset() ? BodyDriver->GetAnimInstance() : nullptr);
	}
}

bool ALGEnemy::PlanArmFall()
{
	// each arm whose highest bone stands more than ArmOverCore over the body's core falls about its shoulder, the
	// way it leans (straight up: out to its side, away from the neck), down to its hand resting on the snow under it
	namespace FF = LGCore::FoeFinish;
	ArmFalls.Reset();
	USkeletalMeshComponent* Body = GetMesh();
	const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || Body->GetNumComponentSpaceTransforms() != Mesh->GetRefSkeleton().GetNum()) return false;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const FTransform C = Body->GetComponentTransform();
	const TArray<FTransform>& Pose = Body->GetComponentSpaceTransforms();
	const float Feet = GetFeetZ();
	const float Core = CoreTopAboveFeet();
	const int32 Neck = Body->GetBoneIndex(TEXT("neck_01"));
	for (const TCHAR* Side : { TEXT("r"), TEXT("l") })
	{
		const int32 Upper = Body->GetBoneIndex(*FString::Printf(TEXT("upperarm_%s"), Side));
		if (Upper == INDEX_NONE) continue;
		FArmFall F;
		F.Bones.Add(Upper);
		// (a bone always comes after its parent in the reference skeleton)
		for (int32 B = Upper + 1; B < Ref.GetNum(); ++B) if (F.Bones.Contains(Ref.GetParentIndex(B))) F.Bones.Add(B);
		const FVector P = C.TransformPosition(Pose[Upper].GetLocation());
		// (the arm's own bones: not IK helpers or a weapon's bones, which draw nothing of the body; in the capture of
		// a bone under Veyr's right arm stood 10.8 m off his shoulder)
		float Top = -1e9f;
		for (const int32 B : F.Bones)
		{
			const FString N = Ref.GetBoneName(B).ToString().ToLower();
			if (N.StartsWith(TEXT("ik")) || N.StartsWith(TEXT("vb")) || N.Contains(TEXT("weapon"))) continue;
			Top = FMath::Max(Top, static_cast<float>(C.TransformPosition(Pose[B].GetLocation()).Z) - Feet);
		}
		// (it falls the way its hand points from the shoulder)
		const int32 Hand = Body->GetBoneIndex(*FString::Printf(TEXT("hand_%s"), Side));
		const FVector Tip = Hand != INDEX_NONE ? C.TransformPosition(Pose[Hand].GetLocation()) : P;
		const float Len = FVector::Dist(Tip, P);
		if (!FF::ArmFalls(Top, Core) || Len < 10.f) continue;
		int32 Far = Upper;
		for (const int32 B : F.Bones) if (FVector::Dist(Pose[B].GetLocation(), Pose[Upper].GetLocation()) > FVector::Dist(Pose[Far].GetLocation(), Pose[Upper].GetLocation())) Far = B;
		const FVector D = (Tip - P).GetSafeNormal();
		FVector Out(D.X, D.Y, 0.f);
		if (Out.Size() < 0.35f)
		{
			Out = Neck != INDEX_NONE ? P - C.TransformPosition(Pose[Neck].GetLocation()) : GetActorRightVector() * (Side[0] == TEXT('r') ? 1.f : -1.f);
			Out.Z = 0.f;
		}
		Out = Out.GetSafeNormal();
		if (Out.IsNearlyZero()) Out = GetActorRightVector();
		// the snow (or rock) under where the hand comes down: world statics only, never a body standing there
		float Snow = Feet;
		const FVector Over = P + Out * Len;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGArmFall), false, this);
		if (GetWorld() && GetWorld()->LineTraceSingleByObjectType(Hit, Over + FVector(0, 0, 200), Over - FVector(0, 0, 600), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			Snow = Hit.ImpactPoint.Z;
		const float Below = FMath::DegreesToRadians(FF::ArmRestBelowDeg(static_cast<float>(P.Z) - Snow, Len));
		const FVector To = (Out * FMath::Cos(Below) - FVector::UpVector * FMath::Sin(Below)).GetSafeNormal();
		const FVector Dm = C.InverseTransformVectorNoScale(D).GetSafeNormal();
		const FVector Tm = C.InverseTransformVectorNoScale(To).GetSafeNormal();
		F.Axis = FVector::CrossProduct(Dm, Tm).GetSafeNormal();
		F.Deg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dm, Tm), -1.f, 1.f)));
		if (F.Axis.IsNearlyZero() || F.Deg < 5.f) continue;
		F.Pivot = Pose[Upper].GetLocation();
		for (const int32 B : F.Bones) F.From.Add(Pose[B]);
		UE_LOG(LogLastGod, Log, TEXT("LGCorpse arm: %s upperarm_%s up to %.0f cm (core %.0f): falls %.0f deg over %.2f s, shoulder to hand %.0f cm, the snow under it %.0f cm under the shoulder; %d bones, the farthest %s %.0f cm off"),
			*GetName(), Side, Top, Core, F.Deg, FF::ArmFall, Len, static_cast<float>(P.Z) - Snow, F.Bones.Num(), *Ref.GetBoneName(Far).ToString(), FVector::Dist(C.TransformPosition(Pose[Far].GetLocation()), P));
		ArmFalls.Add(MoveTemp(F));
	}
	return ArmFalls.Num() > 0;
}

void ALGEnemy::TickArmFall(float Dt)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || !Body->bNoSkeletonUpdate) { ArmFallT = -1.f; return; }
	if (!bArmFallPlanned)
	{
		// (once the last pose has been made: an evaluation started before the kill finishes first)
		if (Body->IsRunningParallelEvaluation()) return;
		bArmFallPlanned = true;
		if (!PlanArmFall())
		{
			// no arm up: posing goes on as before (frozen, it shows the same frame)
			Body->bNoSkeletonUpdate = false;
			ArmFallT = -1.f;
			return;
		}
		// from now on the bones are written here, one set of them (nothing else poses this body again)
		const TArray<FTransform> Now = Body->GetComponentSpaceTransforms();
		Body->SetComponentSpaceTransformsDoubleBuffering(false);
		Body->GetEditableComponentSpaceTransforms() = Now;
		ArmFallT = 0.f;
	}
	else if (ArmFallT >= LGCore::FoeFinish::ArmFall)
	{
		// (down: the frame after its last step, the arm's motion is cleared, or the renderer kept blurring a still arm)
		Body->ClearMotionVector();
		ArmFallT = -1.f;
		return;
	}
	else ArmFallT = FMath::Min(ArmFallT + Dt, LGCore::FoeFinish::ArmFall);
	namespace FF = LGCore::FoeFinish;
	const float U = FF::ArmFallShare(ArmFallT);
	TArray<FTransform>& Pose = Body->GetEditableComponentSpaceTransforms();
	for (const FArmFall& F : ArmFalls)
	{
		const FQuat Q(F.Axis, FMath::DegreesToRadians(F.Deg * U));
		for (int32 I = 0; I < F.Bones.Num(); ++I)
		{
			if (!Pose.IsValidIndex(F.Bones[I])) continue;
			FTransform T = F.From[I];
			T.SetLocation(F.Pivot + Q.RotateVector(F.From[I].GetLocation() - F.Pivot));
			T.SetRotation(Q * F.From[I].GetRotation());
			Pose[F.Bones[I]] = T;
		}
	}
	Body->UpdateBounds();
	Body->MarkRenderTransformDirty();
	// (the skinning on the GPU takes new bones only on a new bone revision, which the animation's own buffer flip makes:
	// written here, the pose moved and the arm on screen stood still, the capture, veyrside1)
	Body->ForceMotionVector();
	if (ArmFallT >= FF::ArmFall)
	{
#if !UE_BUILD_SHIPPING
		float Top = -1e9f;
		FName High;
		for (int32 B = 0; B < Body->GetNumBones(); ++B)
		{
			const FName N = Body->GetBoneName(B);
			const FString L = N.ToString().ToLower();
			if (L.StartsWith(TEXT("ik")) || L.StartsWith(TEXT("vb")) || L.Contains(TEXT("weapon"))) continue;
			const float Z = static_cast<float>(Body->GetBoneLocation(N).Z) - GetFeetZ();
			if (Z > Top) { Top = Z; High = N; }
		}
		UE_LOG(LogLastGod, Log, TEXT("LGCorpse arm: %s down at +%.2f s: its highest bone %s at %.0f cm"), *GetName(), DeathTime, *High.ToString(), Top);
		CorpseHow += FString::Printf(TEXT(", arm down (top %.0f cm)"), Top);
#endif
	}
}

float ALGEnemy::CoreTopAboveFeet() const
{
	// the highest head / neck / spine / pelvis bone of the body over its feet (the corpse watch's measure, on the body)
	const USkeletalMeshComponent* M = GetMesh();
	float Top = -1e9f;
	for (int32 B = 0; M && B < M->GetNumBones(); ++B)
	{
		const FName Name = M->GetBoneName(B);
		const FString N = Name.ToString().ToLower();
		if (N.StartsWith(TEXT("ik")) || N.StartsWith(TEXT("vb")) || N.Contains(TEXT("weapon")) || !(N.Contains(TEXT("head")) || N.Contains(TEXT("neck")) || N.Contains(TEXT("spine")) || N.Contains(TEXT("pelvis")))) continue;
		Top = FMath::Max(Top, static_cast<float>(M->GetBoneLocation(Name).Z));
	}
	return Top < -1e8f ? 0.f : Top - GetFeetZ();
}

void ALGEnemy::StartTopple(const FVector& Away, bool bPosed)
{
	// the pose the blow found stays (frozen) and the whole body goes on over about its feet, from the reel it had
	// to 85 degrees in 0.5 s (falling faster as it goes): its head can only come down. With no reel to follow, the way
	// that lowers it most at 85 degrees (away from the blow, toward it, or to either side)
	bTopple = bLeanPinned = true;
	ToppleT = 0.f;
	FreezeCorpsePose();
	TwistDeg = PrevTwistEff;
	// (each way is tried along its whole path, 15 degrees at a time: the way whose highest point is lowest wins, so the
	// head never comes up on the way over; the reel's own way first, kept unless another is clearly better)
	const FVector A = Away.IsNearlyZero() ? -GetActorForwardVector().GetSafeNormal2D() : Away.GetSafeNormal2D();
	if (bPosed && ToppleLow(A)) return;
	const FVector S = FVector::CrossProduct(FVector::UpVector, A);
	const bool bReel = PrevLeanEff > 10.f && !PrevLeanDir.IsNearlyZero();
	TArray<TPair<FVector, float>> Ways;
	if (bReel) Ways.Add({ PrevLeanDir, PrevLeanEff });
	for (const FVector& D : { A, S, -S, -A }) Ways.Add({ D, 0.f });
	// (the reel's own way starts from the reel; the others start from upright, so the reel is let go of at once: only
	// a way whose path stays under the pose the blow found may do that)
	const float Now = CoreTopAboveFeet();
	float Best = 1e9f;
	int32 Pick = 0;
	for (int32 W = 0; W < Ways.Num(); ++W)
	{
		LeanDir = Ways[W].Key;
		float High = -1e9f;
		for (float Deg = Ways[W].Value; Deg <= 85.01f; Deg += 15.f)
		{
			LeanDeg = FMath::Min(Deg, 85.f);
			ApplyBodyRotation();
			High = FMath::Max(High, CoreTopAboveFeet());
		}
		LeanDeg = 85.f;
		ApplyBodyRotation();
		const float Score = FMath::Max(High - Now, 0.f) * 4.f + CoreTopAboveFeet();
		if (Score < Best - (bReel && W > 0 ? 5.f : 0.f)) { Best = Score; Pick = W; }
	}
	LeanDir = Ways[Pick].Key;
	ToppleFrom = Ways[Pick].Value;
	LeanDeg = ToppleFrom;
	ApplyBodyRotation();
}

void ALGEnemy::ForceCorpseDown(int32 Level)
{
	// the last-resort guarantee (LGEnemy.h)
	USkeletalMeshComponent* Body = GetMesh();
	const float Top = CoreTopAboveFeet();
	FString What;
	UAnimSingleNodeInstance* Clip = Body && Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode && !Body->bPauseAnims ? Body->GetSingleNodeInstance() : nullptr;
	const float Rate = Clip ? FMath::Max(0.1f, Clip->GetPlayRate()) : 1.f;
	const float Left = Clip && Clip->IsPlaying() ? (Clip->GetLength() - Clip->GetCurrentTime()) / Rate : 0.f;
	if (Level == 1 && Left > 0.6f)
	{
		// its death clip has more than 0.6 s to run: the rest plays out in 0.6 s (a clip nearly done ends where it ends:
		// MM_Death_Left / Right_01 end kneeling at about 0.9 m, so that body goes straight to the tip below)
		Clip->SetPlayRate(Rate * FMath::Max(1.f, Left / 0.6f));
		DeathClip = DeathTime + FMath::Min(Left, 0.6f);
		CorpseForced = 1;
		What = FString::Printf(TEXT("clip hurried (%.2f s left at rate %.2f)"), Left, Rate);
	}
	else
	{
		// nothing will bring it down by itself: the pose is frozen and the body tips over the way that lowers it
		CorpseForced = Level == 1 ? 1 : 2;
		FreezeCorpsePose();
		bCorpseTips = bCorpseTipsEarly = false;
		CorpseRewind = 0.f;
		if (Lie < 0.01f) ChooseTipSign();
		bForceTip = true;
		ForceTipT = Lie;
		What = TEXT("frozen and tipped");
	}
	CorpseUpFor = 0.f;
	UE_LOG(LogLastGod, Warning, TEXT("LGCorpse FORCED %s level %d at +%.2f s: top %.2f m over %.2f for 0.8 s, %s; %s"), *GetName(), CorpseForced, DeathTime, Top / 100.f, CorpseThreshold / 100.f, *What, *CorpseHow);
#if !UE_BUILD_SHIPPING
	CorpseHow += FString::Printf(TEXT(", FORCED %d at +%.1f s"), CorpseForced, DeathTime);
#endif
}

void ALGEnemy::TickCorpse(float Dt)
{
	// a body killed partway up from the snow sinks back onto its back over 0.3 s, then holds still
	// (not before the held frame has fully blended in: killed the moment it landed, the get-up capture was still easing
	// in over the flail and the freeze kept a half-risen body, 1.1-2.2 m up, in the deaths QA's air cases)
	if (bCorpseFreezeNext && DeathTime > 0.2f && (LGMotion::DriverMontageWeight(this) > 0.99f || DeathTime > 1.2f)) { bCorpseFreezeNext = false; FreezeCorpsePose(); }
	if (ArmFallT >= 0.f) TickArmFall(Dt);
	if (CorpseRewind > 0.f)
	{
		CorpseRewind = FMath::Max(0.f, CorpseRewind - Dt);
		LGMotion::SetPositionOnDriver(this, CorpseRewindFrom * FMath::InterpEaseInOut(0.f, 1.f, CorpseRewind / CorpseRewindDur, 2.f));
		if (CorpseRewind <= 0.f) bCorpseFreezeNext = true;
	}
	// (no clip fits the body: it goes over at once instead of standing through the clip it has not got)
	// (a lying body settles once it is back on its back)
	const float Settle = bCorpseLying ? 0.45f : bTopple ? ToppleFor + 0.05f : DeathClip > 0.f ? FMath::Max(DeathClip, 0.9f) + 0.25f : 0.1f;
	// the finish runs whatever the body is doing (thrown, held, still falling): a killed foe is gone in time
	TickFinish(Dt, Settle);
	if (bCorpseGone || bAir || State == ELGFoeState::Held) return;
	// the topple, the roll back down, the guarantee and its tip
	if (bLieBack && Lie < 1.f) Lie = FMath::Min(1.f, Lie + Dt / 0.4f);
	if (bTopple && ToppleT < 1.f)
	{
		ToppleT = FMath::Min(1.f, ToppleT + Dt / ToppleFor);
		const float Gone = FMath::InterpEaseIn(0.f, 1.f, ToppleT, 2.f);
		LeanDeg = FMath::Lerp(ToppleFrom, 85.f, Gone);
		if (bToppleRaised) ToppleStep(Gone);
	}
	if (CorpseFixLevel >= 2 && CorpseForced < 2 && LGCore::FoeFinish::MayForceDown(bBodyLies, DeathTime, Settle))
	{
		const bool bOnGround = bCorpseChecked || !GetCharacterMovement()->IsFalling();
		CorpseGrounded = bOnGround ? CorpseGrounded + Dt : CorpseGrounded;
		// (one who goes over from his knees lies by his own bones, LGFoePose.h: a robe or horns that stand off him are no reason to turn him once more)
		CorpseUpFor = bOnGround && !bToppleRaised && CoreTopAboveFeet() > CorpseThreshold ? CorpseUpFor + Dt : 0.f;
		if (CorpseForced == 0 && CorpseUpFor > 0.8f) ForceCorpseDown(1);
		else if (CorpseForced == 1 && CorpseUpFor > 0.6f) ForceCorpseDown(2);
	}
	if (bForceTip && ForceTipT < 1.f)
	{
		ForceTipT = FMath::Min(1.f, ForceTipT + Dt / 0.45f);
		Lie = FMath::Max(Lie, FMath::InterpEaseIn(0.f, 1.f, ForceTipT, 2.f));
	}
	// (the mannequin kinds' clip leaves the body standing in the package, head 1.48 of 1.36 m at +0.6 s: a body
	// that has not dropped 10% by 0.45 s goes over now instead of standing ~1.9 s first)
	// (not with the real death clips: MM_Death_* take longer than 0.45 s to drop the head, and the tip, rolling
	// the body the other way while the clip still fell, stood it back up; after the clip, the check below still tips a
	// body that ended upright)
	if (!bCorpseFix && !bCorpseTipsEarly && !bCorpseChecked && !bCorpseHeroBody && !bBodyLies && DeathClip > 0.f && DeathTime > 0.45f && BoneTopAboveFeet() > StandTop * 0.9f) bCorpseTipsEarly = true;
	if (bCorpseTipsEarly && !bCorpseChecked && DeathTime > 0.35f && CorpseTip < 1.f)
	{
		if (CorpseTip <= 0.f && !ChooseTipSign()) bCorpseTipsEarly = false;
		else
		{
			CorpseTip = FMath::Min(1.f, CorpseTip + Dt * 1.4f);
			Lie = FMath::InterpEaseIn(0.f, 1.f, CorpseTip, 2.f);
		}
	}
	// how far the body's lowest bone hangs over the ground under it (cm)
	auto GapToGround = [this]()
	{
		float Low, Top;
		BodyBoneSpan(GetMesh(), Low, Top);
		if (Low > 1e8f) return 0.f;
		const FVector At = GetActorLocation();
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LGCorpseGround), false, this);
		// (a body that lies is moved up as well as down: through whoever stands on it, LGCore::FoeFinish::LieGround)
		for (int32 Through = 0; Through < LGCore::FoeFinish::LieLooks; ++Through)
		{
			if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Low + 50.f), FVector(At.X, At.Y, Low - 3000.f), ECC_WorldStatic, Q)) return bBodyLies ? LGCore::FoeFinish::LieRestCm - 6.f : 0.f;
			const UPrimitiveComponent* C = Hit.GetComponent();
			if (!bBodyLies || !C || LGCore::FoeFinish::LieGround(Hit.GetActor() && Hit.GetActor()->IsA<APawn>(), Hit.bStartPenetrating, C->GetCollisionObjectType() == ECC_WorldStatic)) return Low - static_cast<float>(Hit.ImpactPoint.Z) - 6.f;
			Q.AddIgnoredComponent(C);
		}
		return LGCore::FoeFinish::LieRestCm - 6.f;   // (nothing but such things: it stays as it lies)
	};
	// a body that lies until its fight takes it (LGCore::FoeFinish::LieStep): on the ground both ways, from early
	// in its clip; it no longer walks or blocks from then
	if (bBodyLies && DeathTime >= LGCore::FoeFinish::LieFrom)
	{
		if (!bBodyLaid)
		{
			bBodyLaid = true;
			GetCharacterMovement()->DisableMovement();
			SetActorEnableCollision(false);
			UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s lies where he falls from +%.2f s, until his fight takes him away"), *GetName(), DeathTime);
		}
		const float Low = GapToGround() + 6.f, Step = LGCore::FoeFinish::LieStep(Low, Dt);
		if (Step != 0.f) AddActorWorldOffset(FVector(0.f, 0.f, Step), false);
#if !UE_BUILD_SHIPPING
		if (static_cast<int32>(DeathTime * 5.f) != static_cast<int32>((DeathTime - Dt) * 5.f) && DeathTime < 6.f)
			UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s lying at +%.2f s: lowest bone %.0f cm over the ground, top %.0f cm over his feet, step %.1f"), *GetName(), DeathTime, Low, BoneTopAboveFeet(), Step);
#endif
	}
	if (DeathTime < Settle) return;
	if (!bCorpseChecked)
	{
		bCorpseChecked = true;
		// a corpse no longer walks or blocks: what moves it from here is this (the ground snap, the tip, the sink)
		GetCharacterMovement()->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// F2: a hero body's clip lays it flat at hip height (the retarget keeps no pelvis drop): down onto the snow
		const float Gap = bBodyLies ? 0.f : GapToGround();
		if (Gap > 2.f) AddActorWorldOffset(FVector(0.f, 0.f, -Gap), false);
		// no clip fitted, or it ended upright: the body tips over onto its back instead (the knockdown lie)
		// (still standing by its core, not a raised arm (TickArmFall's); the check waits for a body in the air, and a
		// guard the Drumback threw comes down with his finish under way: he goes over then, quicker, LGCore::FoeFinish)
		bCorpseTipsLate = FinishSettle >= 0.f && LGCore::FoeFinish::Progress(IsBoss(), FinishSettle, DeathTime - CorpseHeld) > 0.f;
		bCorpseTips = !bCorpseLying && !bTopple && !bForceTip && (bCorpseTipsEarly || LGCore::FoeFinish::TipStarts(CoreTopAboveFeet(), StandTop));
		UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s corpse: clip %.2f s, lowered %.0f cm, head at %.0f of %.0f cm%s"), *GetName(), DeathClip, FMath::Max(0.f, Gap), BoneTopAboveFeet(), StandTop, bCorpseTips ? TEXT(", still upright: tipped over") : TEXT(""));
	}
	if (bCorpseTips && CorpseTip < 1.f)
	{
		if (CorpseTip <= 0.f && !ChooseTipSign()) bCorpseTips = false;
		else
		{
			CorpseTip = FMath::Min(1.f, CorpseTip + Dt * (bCorpseTipsLate ? LGCore::FoeFinish::TipLateRate : DeathClip > 0.f ? 2.2f : 1.6f));
			Lie = FMath::InterpEaseIn(0.f, 1.f, CorpseTip, 2.f);
		}
	}
	// until its finish takes it (TickFinish), the body keeps to the ground under it
	if (FinishSpawned == 0 && !bBodyLies)
	{
		const float Gap = GapToGround();
		if (Gap > 2.f) AddActorWorldOffset(FVector(0.f, 0.f, -FMath::Min(Gap, 400.f * Dt)), false);
	}
}

// ---- the finish (LGCore/LGFoeFinish.h) ----
namespace
{
	// killed foes gone since the benchmark's scene began: how many, and the longest from blow to gone
	int32 GCorpsesGone = 0;
	float GCorpseMaxSeconds = 0.f;
}

void ALGEnemy::ResetCorpseStats()
{
	GCorpsesGone = 0;
	GCorpseMaxSeconds = 0.f;
}

void ALGEnemy::CorpseStats(const UWorld* World, int32& OutGone, float& OutMaxSeconds, int32& OutOverLimit)
{
	OutGone = GCorpsesGone;
	OutMaxSeconds = GCorpseMaxSeconds;
	OutOverLimit = 0;
	// a foe still lying there counts by how long it has been dead (a body that never goes must fail, not pass unseen);
	// a boss's clock stands still while a scene plays over him
	if (World)
		for (TActorIterator<ALGEnemy> It(World); It; ++It)
			if (LGCore::FoeFinish::AtGate(It->IsDead(), It->bCorpseGone, It->HoldsForScene(), It->bBodyLies))
			{
				OutMaxSeconds = FMath::Max(OutMaxSeconds, It->DeathTime);
				if (It->DeathTime > LGCore::FoeFinish::GateLimit) ++OutOverLimit;
			}
}

void ALGEnemy::TickFinish(float Dt, float Settle)
{
	namespace FF = LGCore::FoeFinish;
	if (bCorpseGone) return;
	// a body its fight keeps (LieUntilTaken): no finish; down, it holds nobody and no lens
	if (bBodyLies)
	{
		CorpseHeld += Dt;
		return;
	}
	const bool bBoss = IsBoss();
	// a dead boss stays where he fell while a scene plays over him (Mardun's last speech, the Thornwarden's fall): his
	// finish waits for it (and a foe with a last scene of his own, the Raincaller Captain)
	if (HoldsForScene())
		if (const ALGGameMode* M = GetWorld()->GetAuthGameMode<ALGGameMode>(); M && M->GetDirector())
		{
			// (and through the wait before it, Arin's last word over him: the scene never opens on a body half burned away)
			const bool bSceneOver = !M->GetDirector()->InCutscene() && !M->GetDirector()->IsHoldingNext();
			if (!bSceneOver || bSceneHold) CorpseHeld += Dt;
			bSceneHold = !bSceneOver;
		}
	// the settle time the finish is judged from is taken once, as the body is first ticked dead (a topple or a forced
	// lie changes it later; the finish must not jump)
	if (FinishSettle < 0.f) FinishSettle = Settle;
	const float DeathT = DeathTime - CorpseHeld;
	const float U = FF::Progress(bBoss, FinishSettle, DeathT);
	if (U <= 0.f) return;
	if (FinishStyle < 0)
	{
		FF::EStyle St = FF::StyleOf(TCHAR_TO_UTF8(*LookKey()));
		if (St == FF::EStyle::None) St = bBoss ? FF::EStyle::BossAsh : FF::EStyle::Ash;
		FinishStyle = static_cast<int32>(St);
		// (the whole actor, around its feet: a raider's shield, a warden's lantern and a thornling's briars hang from the
		// actor, not the body mesh, and stood full size in the air while the body crumbled under them)
		FinishBaseScale = GetActorScale3D();
		FinishBaseLoc = GetActorLocation();
		// a corpse no longer moves or blocks from here, whatever state it died in
		GetCharacterMovement()->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s finish: %s at +%.2f s (settle %.2f s)"), *GetName(), UTF8_TO_TCHAR(FF::StyleName(St)), DeathTime, FinishSettle);
	}
	const FF::EStyle St = static_cast<FF::EStyle>(FinishStyle);
	// the effects, each at its share of the finish; on the low effects level (the LowEnd tiers' Smooth and Balanced) a foe
	// spawns only its first low-end one, so eight foes dying together cost what eight blows do
	// (LGCore::FoeFinish::DueBursts; a finish a scene has quieted, bFinishQuiet, lights no attached flame)
	const std::vector<FF::Burst> All = FF::Bursts(St);
	const bool bLowFx = Scalability::GetQualityLevels().EffectsQuality <= 1;
	int Next = FinishSpawned;
	const std::vector<int> Due = FF::DueBursts(St, U, Next, bBoss, bLowFx, bFinishQuiet);
	FinishSpawned = Next;
	for (const int I : Due)
	{
		const FF::Burst& B = All[static_cast<size_t>(I)];
		// (lg.Fire): he burns down in the game's own fire, on his back, hip and knee. Asked before anything is loaded: the old
		// fire was read from storage in the middle of the fight, not shown, and thrown out again
		if (B.bAttach && FCStringAnsi::Strstr(B.System, "NS_Fire") && LGFlames::On())
		{
			ALGBurnFlame::Spawn(GetWorld(), GetActorLocation(), 1.f, 3.f, GetMesh());
			continue;
		}
		UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, UTF8_TO_TCHAR(B.System), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Sys) continue;
		const float Size = FMath::Clamp(BodyHeight() / 180.f, 0.8f, 3.f) / (bBoss ? FMath::Clamp(BodyHeight() / 180.f, 1.f, 3.f) : 1.f);
		const FVector Feet(GetActorLocation().X, GetActorLocation().Y, GetFeetZ());
		if (B.bAttach)
		{
			if (UNiagaraComponent* N = UNiagaraFunctionLibrary::SpawnSystemAttached(Sys, GetMesh(), NAME_None, FVector(0.f, 0.f, B.Up), FRotator::ZeroRotator, FVector(B.Scale * Size), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::AutoRelease))
				FinishAttached.Add(N);
		}
		else
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Sys, Feet + FVector(0.f, 0.f, B.Up * Size), FRotator::ZeroRotator, FVector(B.Scale * Size), true, true, ENCPoolMethod::AutoRelease);
	}
#if !UE_BUILD_SHIPPING
	{
		static FString FinishShots;
		static bool bRead = false;
		static int32 Taken = 0;
		if (!bRead) { bRead = true; FParse::Value(LGLaunch::Line(), TEXT("devCorpseShots="), FinishShots); }
		const int32 Want = U >= 0.66f ? 3 : U >= 0.33f ? 2 : 1;
		if (!FinishShots.IsEmpty() && FinishShotsTaken < Want && Taken < 90)
		{
			FinishShotsTaken = Want;
			++Taken;
			FScreenshotRequest::RequestScreenshot(FPaths::Combine(FinishShots, FString::Printf(TEXT("finish-%s-%s-%03d-%d.png"), UTF8_TO_TCHAR(FF::StyleName(St)), *LookKey(), Taken, Want)), false, false);
		}
	}
#endif
	// the body
	const FF::Shape Sh = FF::ShapeAt(St, U);
	const float Half = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() * static_cast<float>(FinishBaseScale.Z) : 90.f;
	SetActorScale3D(FinishBaseScale * FVector(Sh.ScaleXY, Sh.ScaleXY, Sh.ScaleZ));
	// (the capsule's centre is half its height over the feet: as it flattens, the actor comes down by what it lost)
	SetActorLocation(FinishBaseLoc - FVector(0.f, 0.f, Half * (1.f - Sh.ScaleZ) + Sh.SinkCm), false);
	// (an attached flame dies down before the body is gone, its last particles fading as the body goes; a Wickeye's is
	// pinched out at 60 %)
	if (U > (St == FF::EStyle::Snuff ? 0.6f : 0.75f)) ALGBurnFlame::EndOn(GetMesh());
	if (FinishAttached.Num() && U > (St == FF::EStyle::Snuff ? 0.6f : 0.75f))
	{
		for (UNiagaraComponent* N : FinishAttached) if (N) N->Deactivate();
		FinishAttached.Reset();
	}
	if (Look)
	{
		if (Sh.Burn > 0.f && FF::BurnShown(bFinishQuiet)) Look->SetBurn(Sh.Burn);
		if (Sh.Frost > 0.f) Look->SetFrost(Sh.Frost);
		if (Sh.Flash > 0.f) Look->SetFlash(Sh.Flash);
		if (U > 0.6f) Look->Extinguish();
	}
	if (U >= 1.f)
	{
		bCorpseGone = true;
		for (UNiagaraComponent* N : FinishAttached) if (N) N->Deactivate();
		FinishAttached.Reset();
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		if (!bBoss)
		{
			++GCorpsesGone;
			GCorpseMaxSeconds = FMath::Max(GCorpseMaxSeconds, DeathTime);
		}
		UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s gone at +%.2f s (%s)"), *GetName(), DeathTime, UTF8_TO_TCHAR(FF::StyleName(St)));
		// (low-end phones): a regular foe that is gone stops ticking: the actor, its movement and both skeletal meshes
		// (the hidden motion-matching driver ticks its pose every frame whatever is drawn). Nothing brings a dead foe back;
		// bosses keep theirs (their finishes and scenes read them)
		if (!bBoss && CVarCorpseSleep.GetValueOnGameThread() != 0)
		{
#if !UE_BUILD_SHIPPING
			if (WatchClock >= 0.f && !(WatchFlags & 8)) WatchCorpse(-1.f);
#endif
			SetActorTickEnabled(false);
			TInlineComponentArray<UActorComponent*> Comps(this);
			for (UActorComponent* C : Comps) if (C) C->SetComponentTickEnabled(false);
			if (AController* Ctl = GetController()) Ctl->SetActorTickEnabled(false);
		}
	}
}

// ---- the corpse watch (see LGEnemy.h) ----
float ALGEnemy::CorpseTop(FString* Who) const
{
	// the highest head / neck / spine / pelvis bone of any visible skeletal mesh of this foe, over the ground under it
	float Top = -1e9f;
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
	for (const USkeletalMeshComponent* M : Meshes)
	{
		if (!M || !M->IsRegistered() || !M->IsVisible() || M->bHiddenInGame || !M->GetSkeletalMeshAsset()) continue;
		for (int32 B = 0; B < M->GetNumBones(); ++B)
		{
			const FString N = M->GetBoneName(B).ToString().ToLower();
			if (N.StartsWith(TEXT("ik")) || N.StartsWith(TEXT("vb")) || N.Contains(TEXT("weapon")) || !(N.Contains(TEXT("head")) || N.Contains(TEXT("neck")) || N.Contains(TEXT("spine")) || N.Contains(TEXT("pelvis")))) continue;
			const float Z = static_cast<float>(M->GetBoneLocation(M->GetBoneName(B)).Z);
			if (Z > Top) { Top = Z; if (Who) *Who = M->GetName(); }
		}
	}
	// (over the body's own feet, not the ground traced under it: in the gorge that trace met ice shelves and bridges and
	// swung by a metre; nothing visible (the lens hid it, or it sank away) reads as no sample)
	return Top < -1e8f ? -1e9f : Top - GetFeetZ();
}

void ALGEnemy::WatchCorpse(float Dt)
{
	static FString ShotDir;
	static bool bShotDirRead = false;
	static TArray<FString> Shots;
	static uint64 ShotFrame = 0;
	static int32 Kills = 0;
	if (!bShotDirRead) { bShotDirRead = true; FParse::Value(LGLaunch::Line(), TEXT("devCorpseShots="), ShotDir); }
	// one frame request per rendered frame (a second request in the same frame replaces the first)
	if (Shots.Num() && ShotFrame != GFrameCounter) { ShotFrame = GFrameCounter; FScreenshotRequest::RequestScreenshot(Shots[0], false, false); Shots.RemoveAt(0); }
	if (WatchFlags & 8) return;
	auto Flush = [this]()
	{
		WatchFlags |= 8;
		FString T;
		for (const FVector2f& P : CorpseTrace) T += FString::Printf(TEXT(" %.1f:%.2f"), P.X, P.Y);
		UE_LOG(LogLastGod, Log, TEXT("LGCorpse %s #%d %s: stood %.2f m, lowest %.2f m,%s%s%s trace%s"), *GetName(), WatchSeq, *CorpseHow, WatchStand / 100.f, WatchMin / 100.f,
			(WatchFlags & 1) ? TEXT(" went down") : TEXT(" never went down"), (WatchFlags & 2) ? TEXT(", ROSE") : TEXT(""), (WatchFlags & 4) ? TEXT(", STANDING") : TEXT(""), *T);
	};
	if (Dt < 0.f) { Flush(); return; }
	const bool bShots = !ShotDir.IsEmpty();
	auto Shot = [&](const FString& Tag)
	{
		if (bShots && Shots.Num() < 40) Shots.Add(FPaths::Combine(ShotDir, FString::Printf(TEXT("corpse-%03d-%s-%s.png"), WatchSeq, *LookKey(), *Tag)));
	};
	if (WatchClock < 0.f)
	{
		WatchClock = 0.f;
		WatchSeq = ++Kills;
		WatchStand = FMath::Max3(CorpseTop(), UprightTop, 100.f * static_cast<float>(GetActorScale3D().Z));
		// (the pose at the kill counts: a body killed low that came up before the first sample read "went down" never,
		// so its rise was not caught, the deaths QA's hauled kills: 0.18 m at the kill, 1.37 m at +0.6 s)
		WatchMin = KillTop > 0.f ? KillTop : 1e9f;
		if (KillTop > 0.f && KillTop < WatchStand * 0.5f) WatchFlags |= 1;
		WatchNext = 0.f;
		CorpseTrace.Reset();
		CorpseTrace.Add(FVector2f(0.f, KillTop / 100.f));
	}
	const float Was = WatchClock;
	WatchClock += Dt;
	if (bShots && WatchSeq <= 80)
		for (float At : { 0.3f, 1.2f, 2.5f, 4.5f, 7.f, 10.5f })
			if (Was < At && WatchClock >= At) Shot(FString::Printf(TEXT("t%04.1f"), At));
	if (WatchClock < WatchNext && WatchClock < 14.f) return;
	WatchNext = WatchClock + 0.25f;
	FString Who;
	const float Top = bCorpseGone || IsHidden() ? -1e9f : CorpseTop(&Who);
	if (Top < -1e8f) { if (WatchClock >= 14.f || bCorpseGone) Flush(); return; }
	CorpseTrace.Add(FVector2f(FMath::RoundToFloat(WatchClock * 10.f) / 10.f, Top / 100.f));
	WatchMin = FMath::Min(WatchMin, Top);
	if (Top < WatchStand * 0.5f) WatchFlags |= 1;
	const USkeletalMeshComponent* Body = GetMesh();
	auto Driving = [&]()
	{
		const UAnimInstance* AI = Body ? Body->GetAnimInstance() : nullptr;
		const UAnimInstance* DI = BodyDriver && BodyDriver->GetSkeletalMeshAsset() ? BodyDriver->GetAnimInstance() : nullptr;
		const UAnimMontage* M = AI ? AI->GetCurrentActiveMontage() : nullptr;
		const UAnimMontage* DM = DI ? DI->GetCurrentActiveMontage() : nullptr;
		return FString::Printf(TEXT("top on %s, body %s%s, driver %s%s, lie %.2f, tips %d/%d, checked %d, state %d, air %d, health %.0f, collision %d, move mode %d"), *Who,
			Body && Body->GetAnimationMode() == EAnimationMode::AnimationSingleNode ? TEXT("single-node") : TEXT("anim BP"), M ? *FString::Printf(TEXT(" montage %s"), *M->GetName()) : TEXT(""),
			BodyDriver && BodyDriver->bHiddenInGame ? TEXT("hidden") : TEXT("SHOWN"), DM ? *FString::Printf(TEXT(" montage %s"), *DM->GetName()) : TEXT(""), Lie, bCorpseTipsEarly, bCorpseTips, bCorpseChecked,
			static_cast<int32>(State), bAir, Health ? Health->GetHealth() : -1.f, static_cast<int32>(GetCapsuleComponent()->GetCollisionEnabled()), static_cast<int32>(GetCharacterMovement()->MovementMode.GetValue()));
	};
	// back up: down once, now over 60% of its standing height and 60 cm over its lowest
	if ((WatchFlags & 1) && !(WatchFlags & 2) && Top > WatchStand * 0.6f && Top > WatchMin + 60.f)
	{
		WatchFlags |= 2;
		UE_LOG(LogLastGod, Warning, TEXT("LGCorpse ROSE %s #%d at +%.2f s: %.2f m (stood %.2f, lowest %.2f), %s; %s"), *GetName(), WatchSeq, WatchClock, Top / 100.f, WatchStand / 100.f, WatchMin / 100.f, *CorpseHow, *Driving());
		Shot(FString::Printf(TEXT("ROSE-%04.1f"), WatchClock));
	}
	// never down: still over 60% of its standing height 3.5 s after the kill
	if (!(WatchFlags & 1) && !(WatchFlags & 4) && WatchClock > 3.5f && Top > WatchStand * 0.6f)
	{
		WatchFlags |= 4;
		UE_LOG(LogLastGod, Warning, TEXT("LGCorpse STANDING %s #%d at +%.2f s: %.2f m (stood %.2f), %s; %s"), *GetName(), WatchSeq, WatchClock, Top / 100.f, WatchStand / 100.f, *CorpseHow, *Driving());
		Shot(FString::Printf(TEXT("STANDING-%04.1f"), WatchClock));
	}
	if (WatchClock >= 14.f || bCorpseGone) Flush();
}

void ALGEnemy::ForceWindup(float Seconds)
{
	if (IsDead() || bAir) return;
	bLunge = bHeavy = bHit = false;
	ComboLeft = 0;
	Plan = ELGFoePlan::None;
	WindupDuration = 0.85f;
	SetState(ELGFoeState::Windup, Seconds);
	AttackTime = 0.f;
	if (const ALGCharacter* A = Arin()) SetActorRotation(FRotator(0.f, (A->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f));
	LGAnim::Play(this, TEXT("Foe_Strike"), Seconds + 0.32f + 0.6f);
}

void ALGEnemy::ForceAir(float UpCm, float VerticalSpeed)
{
	if (IsDead()) return;
	AddActorWorldOffset(FVector(0.f, 0.f, UpCm), false, nullptr, ETeleportType::TeleportPhysics);
	Juggle = 0;
	EnterAir(VerticalSpeed);
}

void ALGEnemy::ApplyBodyRotation()
{
	const FQuat Base = (FRotator(0.f, -90.f, 0.f) + FRotator(0.f, 0.f, -82.f * Lie * (TipSign < 0 ? -1.f : 1.f))).Quaternion();
	// snap away in 0.05 s, settle back over ~0.35 s
	const float Profile = bLeanPinned ? 1.f : LeanTime < 0.05f ? LeanTime / 0.05f : FMath::Exp(-(LeanTime - 0.05f) * 2.2f);
	FQuat Lean = FQuat::Identity;
	if (Profile > 0.01f && !LeanDir.IsNearlyZero())
	{
		const FVector Away = GetActorTransform().InverseTransformVectorNoScale(LeanDir);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal();
		if (!Axis.IsNearlyZero()) Lean = FQuat(Axis, FMath::DegreesToRadians(LeanDeg * Profile));
		Lean = Lean * FQuat(FVector::UpVector, FMath::DegreesToRadians(TwistDeg * Profile));
	}
	// (killed on his knees he is raised as he goes over: head and trunk stay on the ground, LGFoePose.h)
	const FVector Raised = ToppleAt + FVector(0.0, 0.0, ToppleUp);
	LGMotion::SetBodyActorSpace(GetMesh(), Lean * Base, bToppleRaised ? &Raised : nullptr);
}

void ALGEnemy::HoldStagger(float Seconds)
{
	if (IsDead() || bAir) return;
	// an elite is not reeled by a light chain's haul (0.95 s each, the captain spent 40-50% of his fight in it);
	// a power bind (2 s) still holds it
	if (Unleashed() && !IsBoss() && Role() == LGCore::Difficulty::ERole::Elite && Seconds < 1.5f && !PoiseState.IsBroken()) { NoteReject(TEXT("elite_resists_haul")); return; }
	SetState(ELGFoeState::Stagger, FMath::Max(Timer, Seconds));
}

void ALGEnemy::Parried(const FVector& From, float Seconds)
{
	// r2: a parried sweep reels the Drowned King open (LGCore::MardunFight::ParryOpen, blows take TakesOpen)
	if (Kind == ELGFoeKind::Mardun && MardunFightOn()) { Seconds = LGCore::MardunFight::ParryOpen; MardunOpenLeft = Seconds; ++MardunProbe.Parries; ++MardunProbe.Openings; ShowBossRing(FVector::ZeroVector, 0.f, 0.f); }
	if (HasPoise()) PoiseState.Apply(LGCore::Poise::EBlow::Parry);
	if (Unleashed() && !IsBoss() && Role() == LGCore::Difficulty::ERole::Elite) NoteReject(TEXT("elite_via_parry"));
	SetState(ELGFoeState::Stagger, Seconds);
	PoiseTimer = 0.f;
	ComboLeft = 0;
	KindAttack = NAME_None; // release F13
	bLunge = false;
	StopAnimMontage();
	// (one reel stretched over the whole of it was slow motion: he reels a second, and is spent for the rest)
	LGAnim::Play(this, TEXT("Foe_Hit"), Seconds >= 1.f + LGCore::FoePose::OwedFrom && CanPose(LGCore::FoePose::EMoment::Spent) ? 1.f : Seconds);
	if (IsBigFoe()) AddBreak(30.f); else SetOpen(2.f); // v0.7
	Shove(GetActorLocation() - From, 12.f); // a parry throws him back at 12 m/s
}

void ALGEnemy::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// (LGCore/LGFoeFall.h): landed deep under the ground he left: down as anyone thrown is, and dead in a moment
	// (WatchFall). No bounce first
	{
		const double Feet = GetFeetZ() / 100.0, Speed = -GetVelocity().Z / 100.0;
		const bool bDeep = !IsDead() && FallDoom < 0.f && FallsCount() && FallWatch.LandsDead(Feet, Speed);
		if (bDeep) { FallUnder = static_cast<float>(FallWatch.UnderM(Feet)); FallDoom = static_cast<float>(LGCore::FoeFall::DoomS); bSpiked = false; }
#if !UE_BUILD_SHIPPING
		else if (!IsDead() && FallWatch.UnderM(Feet) >= 2.0) UE_LOG(LogLastGod, Log, TEXT("LGFall: %s (%s) landed %.1f m under the ground he left at %.1f m/s and lives"), *GetName(), *LookKey(), FallWatch.UnderM(Feet), Speed);
#endif
		if (bDeep && !bAir) ForceDown(KnockdownTime);
	}
	if (!bAir) return;
	// Ember Spike: spiked into the ground, it bounces once and stays juggle-able
	if (bSpiked && !IsDead())
	{
		bSpiked = false;
		LaunchCharacter(FVector(0.f, 0.f, 500.f), false, true);
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("crack"), GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator::ZeroRotator, 0.5f);
		if (ALGCharacter* A = Arin()) if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->AddTrauma(0.4f);
		return;
	}
	bAir = false;
	Juggle = 0;
	MagnetLeft = 0.f;
	GetCharacterMovement()->GravityScale = 1.f;
	// a body thrown down hits the ground
	LGAudio::Cause(this, TEXT("foe.landed"), GetActorLocation(), IsDead() ? TEXT("dead") : TEXT("knocked down"));
	LGAudio::Event(this, TEXT("foe.bodyfall"), GetActorLocation(), IsBigFoe() ? 1.f : 0.85f, IsDead() ? TEXT("dead") : TEXT("knocked down"));
	if (!IsDead()) SetState(ELGFoeState::Down, KnockdownTime);
}

void ALGEnemy::ApplyKnockback(float Dt)
{
	if (Knock.SizeSquared() < 1.f) return;
	FHitResult Wall;
	const float Speed = Knock.Size();
	AddActorWorldOffset(Knock * Dt, true, &Wall);
	// wall bounce: shoved faster than 6 m/s into a wall, rock or house, it comes off at 40%
	if (Wall.bBlockingHit && Speed > 600.f && !IsDead() && !Cast<APawn>(Wall.GetActor()))
	{
		const FVector N = Wall.ImpactNormal.GetSafeNormal2D();
		const float Dot = FVector::DotProduct(Knock, N);
		if (Dot < 0.f)
		{
			Knock = (Knock - 2.f * Dot * N) * 0.4f;
			FLGHit Bounce;
			Bounce.Damage = 6.f;
			Bounce.Stagger = ELGStagger::Stagger;
			Bounce.HitStop = 0.06f;
			Bounce.Source = ELGSource::Wall;
			Bounce.MoveId = TEXT("wall");
			Bounce.From = GetActorLocation() - N * 100.f;
			ReceiveHit(Bounce);
			if (!IsDead() && !bAir) Timer = Rule(LGCore::FoeBrain::Openings) ? FMath::Max(Timer, 0.5f) : 0.5f; // (the wall does not end his opening)
		}
	}
	Knock *= FMath::Exp(-Dt * 12.f);
}

// ---- the brain ----
void ALGEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// the hit flash and the reel run on real time, so they show through the hit-stop freeze
	if (FlashLeft > 0.f)
	{
		FlashLeft -= FApp::GetDeltaTime();
		if (FlashLeft <= 0.f) GetMesh()->SetOverlayMaterial(nullptr);
	}
	LeanTime += FApp::GetDeltaTime();
	ApplyBodyRotation();
	// a foe's steps (a giant's tread); none while thrown, down, held or dead
	if (!bDummy && !IsDead() && !bAir && (State == ELGFoeState::Chase || State == ELGFoeState::Idle || State == ELGFoeState::Recover || State == ELGFoeState::Windup || State == ELGFoeState::Strike))
		LGFootsteps::Tick(this, FootState, FMath::Min(DeltaSeconds, 0.1f), true, TEXT("foestep"), IsGiant());
#if !UE_BUILD_SHIPPING
	if (IsDead()) WatchCorpse(FMath::Min(DeltaSeconds, 0.1f)); // (game time: a hit-stop holds it too)
#endif
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	if (Dt <= 0.f) return; // hit-stop
	if (WatchFall(DeltaSeconds)) return; // (LGCore/LGFoeFall.h): before anything a scene or a finisher holds back below
	SinceStruck += Dt;
	EvadeLeft = FMath::Max(0.f, EvadeLeft - Dt);
	if (DiveLeft > 0.f)
	{
		// (quick off his feet, slowing as he rolls: 1 - (1 - u)^2 of the way)
		const float From = FMath::Square(DiveLeft / DiveFor);
		DiveLeft = FMath::Max(0.f, DiveLeft - Dt);
		AddActorWorldOffset(DiveWay * (From - FMath::Square(DiveLeft / DiveFor)), true);
	}
	// a living foe is never left inside a rock, a wall or a hut (thrown or pulled against one, set down there by a
	// grab, spawned where one stands): five times a second, LGSolid.h
	if (!IsDead() && State != ELGFoeState::Held && (SolidCheck -= Dt) <= 0.f) { SolidCheck = 0.2f; LGSolid::PushOut(this, 3.f); }
	// (low-end phones): a regular foe far off (25 m+) and not drawn for half a second, only standing or chasing, poses
	// its hidden motion-matching driver and its body ten times a second instead of every frame (montages and notifies keep
	// their time: a longer step, not a skipped one); seen again, near, or in any other state, every frame
	if (BodyDriver && !IsBoss() && CVarFoeFarTick.GetValueOnGameThread() != 0 && (FarCheck -= Dt) <= 0.f)
	{
		FarCheck = 0.25f;
		const ALGCharacter* Near = Arin();
		const bool bCalm = !IsDead() && !bAir && Near && (State == ELGFoeState::Chase || State == ELGFoeState::Idle);
		const double D2 = Near ? FVector::DistSquared(GetActorLocation(), Near->GetActorLocation()) : 0.0;
		const bool bFar = bCalm && D2 > FMath::Square(2500.f) && !GetMesh()->WasRecentlyRendered(0.5f);
		// (lg.FoeMidTickM, set per tier): a foe in view but this far off, only standing or chasing, poses its
		// driver at 20 Hz (the drawn body's own update-rate optimisation already thins it); off at 0
		const float MidM = CVarFoeMidTickM.GetValueOnGameThread();
		const bool bMid = !bFar && bCalm && MidM > 0.f && D2 > FMath::Square(MidM * 100.f);
		const float Interval = bFar ? 0.1f : bMid ? 0.05f : 0.f;
		if (BodyDriver->PrimaryComponentTick.TickInterval != Interval)
		{
			BodyDriver->SetComponentTickInterval(Interval);
			GetMesh()->SetComponentTickInterval(Interval);
		}
	}
	TickPose(Dt); // (LGFoeBody.cpp): the swing on its blow, and what he shows in his opening; before anything can end this tick
	if (TickSignature(Dt)) return;
	// the Warden's hammer finisher holds the fight while its prompts are up
	const bool bFinishing = TickHammerFinisher(Dt);
	if (bFinishing && HammerFinisher.Starts == 1 && !bVeyrFinishTold) { bVeyrFinishTold = true; LGEventsRuntime::MomentReached(1, TEXT("boss_finish")); }
	if (bFinishing) return;
	// the Drowned King's beatdown holds the fight while it runs (LGMardunRuntime.cpp)
	if (TickMardunFinish()) return;
	// nobody attacks through a cutscene (or a swing across a gap)
	if (const ALGCharacter* Hero = Arin(); Hero && Hero->IsCinematic() && !IsDead()) return;
	// a raider standing its ground holds v0.10's fighting stance (Manny's relaxed idle read as "limp, bolt upright")
	{
		const bool bStand = !IsDead() && !bAir && (State == ELGFoeState::Idle || State == ELGFoeState::Chase) && GetVelocity().Size2D() < 30.f && !(bWantsMove && State == ELGFoeState::Chase);
		const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
		// (held back by the practice, a raider stands in its calm idle; the weapon-ready stance, the
		// Ashguard's raising its sword, read as a swing that never landed)
		const ULGAttackTokenSubsystem* Hold = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
		const bool bHeldBack = !IsBoss() && Hold && Hold->IsHeldBack();
		if (bHeldBack && LGAnim::IsPlaying(this, TEXT("Foe_Ready"))) LGAnim::Stop(this, TEXT("Foe_Ready"), 0.3f);
		else if (bStand && !bHeldBack && Anim && !Anim->IsAnyMontagePlaying())
		{
			// (LGFoeBody.cpp: crouched, he waits out a short stop as he is, his head must not bob; and a shield stays up)
			if (!bProwls && !(bShield && ShowPose(LGCore::FoePose::EMoment::Stop, 600.f))) LGAnim::Play(this, TEXT("Foe_Ready"), 2.4f);
		}
		// (the stance loops in its montage now (LGAnim.cpp), so it is let go whenever he no longer stands his
		// ground, moving or not: played once it ended by itself within 2.4 s, and a raider thrown into the air or put
		// into another state at a standstill would now hold it for good)
		else if (!bStand && LGAnim::IsPlaying(this, TEXT("Foe_Ready"))) LGAnim::Stop(this, TEXT("Foe_Ready"), 0.2f);
	}
	ApplyKnockback(Dt);
	if (IsDead())
	{
		// however he fell (a blow, Pyre Bind, a finisher), his fight's boss-moves summary, once
		if (IsBoss() && !bBossSummaryLogged) { if (InBossMove()) EndBossMove(); CustomTimeDilation = 1.f; LogBossSummary(TEXT("death")); }
		DeathTime += Dt;
		// killed mid-juggle, a body whose Landed never fires (AIR-01's case) settled never: no ground snap, no sink
		if (bAir)
		{
			MagnetLeft = 0.f;
			AirGroundedFor = GetCharacterMovement()->IsFalling() ? 0.f : AirGroundedFor + Dt;
			if (AirGroundedFor > 0.15f || DeathTime > 5.f) { bSpiked = false; FHitResult None; Landed(None); }
		}
		TickCorpse(Dt);
		return;
	}
	// the body's own standing height (to tell "killed where it lies"), measured now and then while it stands
	if (!bAir && (State == ELGFoeState::Idle || State == ELGFoeState::Chase) && (UprightProbe -= Dt) <= 0.f) { UprightProbe = 1.f; UprightTop = FMath::Max(UprightTop, BoneTopAboveFeet()); }
	// the grab window and the Break gauge run down; a held foe is placed by Arin's grab
	OpenLeft = FMath::Max(0.f, OpenLeft - Dt);
	BreakLock = FMath::Max(0.f, BreakLock - Dt);
	if (BrokenLeft > 0.f && (BrokenLeft -= Dt) <= 0.f) { BrokenLeft = 0.f; Break = 0.f; BreakLock = 8.f; }
	if (State == ELGFoeState::Held) return;
	if (bAir)
	{
		// release AIR-01 safety net: Air without falling for 0.15 s runs the landing (the only place bAir clears)
		if (!GetCharacterMovement()->IsFalling() && MagnetLeft <= 0.f)
		{
			AirGroundedFor += Dt;
			if (AirGroundedFor > 0.15f)
			{
				FHitResult None;
				Landed(None);
				return;
			}
		}
		else AirGroundedFor = 0.f;
		if (MagnetLeft > 0.f)
		{
			const float K = FMath::Min(1.f, Dt / MagnetLeft);
			FVector Step = (Magnet - GetActorLocation()) * K;
			Step.Z = 0.f;
			AddActorWorldOffset(Step, true);
			MagnetLeft -= Dt;
		}
		return;
	}
	ALGCharacter* A = Arin();
	if (!A) return;
	Timer -= Dt;
	PoiseTimer = FMath::Max(0.f, PoiseTimer - Dt);
	// an elite reeling past EliteMaxReel (short gaps between reels count as one) shakes free and refuses any reel
	// but a freeze for EliteArmour: whatever renewed it, the Raincaller Captain was held 15-22 s at a time
	ShrugLeft = FMath::Max(0.f, ShrugLeft - Dt);
	if (State == ELGFoeState::Stagger) { ReelFor += Dt; OutOfReel = 0.f; }
	else if ((OutOfReel += Dt) > 0.5f) ReelFor = 0.f;
	if (State == ELGFoeState::Stagger && ReelFor > LGCore::Difficulty::EliteMaxReel && FrozenLeft <= 0.f && Unleashed() && !IsBoss() && !bDummy && Role() == LGCore::Difficulty::ERole::Elite)
	{
		NoteReject(TEXT("elite_shrugs_reel"));
		ShrugLeft = LGCore::Difficulty::EliteArmour;
		PoiseTimer = FMath::Max(PoiseTimer, LGCore::Difficulty::EliteArmour);
		ReelFor = 0.f;
		SetState(ELGFoeState::Chase, 0.f);
	}
	PoiseState.Tick(Dt);
	// dazzled by a lens bursting nearby: reeling, no attacks
	if (DazzleLeft > 0.f && (DazzleLeft -= Dt) > 0.f && State != ELGFoeState::Stagger && State != ELGFoeState::Down) SetState(ELGFoeState::Stagger, DazzleLeft);
	AttackTime += Dt;
	WindupElapsed += Dt;
	const FVector ToArin = (A->GetActorLocation() - GetActorLocation()) * FVector(1, 1, 0);
	const float Dist = ToArin.Size() / 100.f;
	// (QA): Mardun's fight probe, and every boss's and giant's feet against the floor under lg.QAFeetProbe
	if (IsBoss() || IsGiant()) { TickFeetSnap(Dt); TickMardunProbe(Dt, Dist); }
	if (Kind == ELGFoeKind::Mardun && MardunFightOn()) TickMardunR2(Dt, Dist);
	// a boss mid-move (in the air, gone, holding Arin) finishes it before anything else runs his AI: a phase turn
	// or a howl taking over would leave him hidden, or Arin held
	// (a move under way, or the forced escape after four blows in a row, goes before Veyr's phases: bm3 saw a howl hold it)
	// 1.0.49 combat: Mardun's dive and beatdown own his body: no power move starts in them (cap-mardun-3: four blows on
	// him as he sank forced a grab, which stood him up in the middle of the dive and held the dive's clock 2.5 s)
	const bool bMardunOwns = MardunDive.Active() || MardunFinish.Active();
	if (LGCoastFoe::Drives(this, Dt)) return; // (part 13: he has lost Arin in steam, or goes for a pot)
	MindTick(Dt, Dist); // (LGFoeMind.cpp): what Arin did, which blow comes next
	TickLedge(Dt); // (LGFoeLedge.cpp)
	if (Kind == ELGFoeKind::Veyr) TickVeyrDodge(); // (before all that returns early: the leap is a blow too)
	if (IsBoss() && !bMardunOwns && (InBossMove() || (bBossProfileSet && BossMovesState.BeatingPending()))) { TickBossMoves(Dt, Dist, ToArin); return; }
	// Veyr's three phases run their own turns (LGVeyrFight.cpp); every other boss turns once at half health
	if (Kind == ELGFoeKind::Veyr && VeyrPhased()) { if (TickVeyr(Dt, Dist)) return; }
	else if (IsBoss() && Phase == 1 && GetHealthFraction() < 0.5f) { Phase = 2; OnPhaseTwo(); }
	if (bRoarOwed) bRoarOwed = !RoarNow(); // (LGFoes.cpp)
	// 1.0.42: every boss keeps moving and has its power moves (LGBossMovesRuntime.cpp)
	if (IsBoss() && !bMardunOwns && TickBossMoves(Dt, Dist, ToArin)) return;
	// the new kinds' own timers and states (rising, frozen, submerged, ranged attacks)
	if (TickKind(Dt, Dist, ToArin)) return;
	MindTells(Dt, Dist); // (LGFoeMind.cpp): the glow, the flash and the marks have the last word

	// the body lies flat while down and rises during the get-up (a placeholder for a get-up capture)
	Lie = bDriverGetup ? 0.f : State == ELGFoeState::Down ? 1.f : State == ELGFoeState::Getup ? FMath::Clamp(Timer / Getup, 0.f, 1.f) : 0.f;

		switch (State)
	{
	case ELGFoeState::Idle:
		if (Dist < 17.f) State = ELGFoeState::Chase;
		break;
	case ELGFoeState::Stagger:
		if (Timer <= 0.f) State = ELGFoeState::Chase;
		break;
	case ELGFoeState::Down:
		if (Timer <= 0.f) SetState(ELGFoeState::Getup, Getup);
		break;
	case ELGFoeState::Getup:
		if (Timer <= 0.f) SetState(ELGFoeState::Chase, 0.f);
		break;
	case ELGFoeState::Chase:
		TickChase(Dt, Dist, ToArin);
		break;
	case ELGFoeState::Windup:
		// (Mardun's wave stays on the line he has drawn for its last WaveLockS, so a step aside gets out of it)
		if (Timer > (Kind == ELGFoeKind::Mardun && KindAttack == TEXT("wave") && MardunFightOn() ? LGCore::MardunFight::WaveLockS : 0.25f)) SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, ToArin.Rotation().Yaw, FMath::RadiansToDegrees(1.5f) * Dt), 0.f));
		if (Timer <= 0.f)
		{
			SetState(ELGFoeState::Strike, bHeavy ? 0.65f : 0.32f);
			AttackTime = 0.f;
		}
		break;
	case ELGFoeState::Strike:
		TickStrike(Dt, Dist);
		break;
	case ELGFoeState::Recover:
		if (Timer <= 0.f) State = ELGFoeState::Chase;
		break;
	default:
		break;
	}
}

void ALGEnemy::DefendLane(ALGDrumback* Mount)
{
	GuardMount = Mount;
}

void ALGEnemy::DiveAside(const FVector& Way, float Seconds)
{
	if (IsDead() || bAir || State == ELGFoeState::Held || State == ELGFoeState::Down || Seconds <= 0.f) return;
	if (State == ELGFoeState::Windup || State == ELGFoeState::Strike) { KindAttack = NAME_None; bLunge = false; }
	SetState(ELGFoeState::Chase);
	SetActorRotation(FRotator(0.f, Way.Rotation().Yaw, 0.f));
	GetCharacterMovement()->StopMovementImmediately();
	DiveWay = Way * FVector(1.f, 1.f, 0.f);
	DiveFor = DiveLeft = Seconds;
	EvadeLeft = FMath::Max(EvadeLeft, Seconds);
	LGAnim::Play(this, TEXT("Foe_Dodge"), Seconds);
}

void ALGEnemy::TickChase(float Dt, float Dist, const FVector& ToArin)
{
	SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, ToArin.Rotation().Yaw, (Rule(LGCore::FoeBrain::Gaits) && !IsBoss() ? LGCore::FoeBrain::TurnDegS(BrainKind()) : FMath::RadiansToDegrees(4.5f)) * Dt), 0.f));
	if (bDummy)
	{
		// a staged foe never attacks, but walks back in after a shove, as he does in a fight
		if (Dist > 3.5f && !bDummyStill)
		{
			GetCharacterMovement()->MaxWalkSpeed = 310.f;
			AddMovementInput(ToArin.GetSafeNormal(), 1.f);
		}
		return;
	}
	if (EvadeLeft > 0.f) return; // (a roll or a step carries the body; it chases again when it lands)
	IdleTime += Dt;
	ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>();
	const bool bBoss = IsBoss(), bHolder = bBoss || (Tokens && Tokens->HoldsToken(this));
	// the token holder picks how it comes in; a lunge only from beyond 3.3 m
	// (Godslayer's foes chain the second blow more often, LGCore::Difficulty::ComboChance; Story and Warrior 35%)
	// (lg.FoeAggro 2: every foe holds a token; combos far more often, LGCore::Difficulty::UnleashedComboChance)
	const bool bUnleashed = Unleashed();
	const LGCore::Difficulty::EMode Mode = ULGSaveSubsystem::Difficulty(this);
	if (bHolder && !bBoss && Plan == ELGFoePlan::None) Plan = Dist > 3.3f && FMath::FRand() < 0.4f ? ELGFoePlan::Lunge : FMath::FRand() < (bUnleashed ? LGCore::Difficulty::UnleashedComboChance(Mode) : LGCore::Difficulty::ComboChance(Mode)) ? ELGFoePlan::Combo : ELGFoePlan::Single;
	if (!bHolder) Plan = ELGFoePlan::None;
	const ALGDrumback* Mount = GuardMount.Get();
	bool bIntercept = false;
	if (Mount && bHolder && Mount->GetScene().InSaddle())
	{
		const float Closing = -FVector::DotProduct(ToArin.GetSafeNormal(), Mount->GetActorForwardVector()) * Mount->GetScene().Speed;
		bIntercept = LGCore::Drumback::Intercept(Dist, Closing);
		if (bIntercept) Plan = ELGFoePlan::Lunge;
	}
	if (Mount && !bIntercept && Mount->KeepsLane(this)) return; // (a gate guard stands to his line, turned to it, until it is on him)
	// 1.0.39 (148): held back by the practice, every raider (the holder too) keeps to a ring about 3.5 m out
	const bool bHeldBack = !bBoss && Tokens && Tokens->IsHeldBack();
	if (!bHeldBack) Paces = LGCore::FoePose::LessonPace();
	const bool bAggro = Aggro();
	// a punish. Arin took a heartwood orb, swung at nothing near this foe (his string on, this foe not struck for
	// WhiffAfter), or this foe just guarded his blow: it comes in from as far as PunishReach, with a quicker wind-up, no delay
	const ALGCharacter* Hero = Arin();
	const bool bWhiff = Hero && Hero->GetCombo() && Hero->GetCombo()->IsAttacking() && SinceStruck > LGCore::Difficulty::WhiffAfter;
	// (a whiff is punished from striking reach; a heal or a guard's strike-back from as far as PunishReach, with a lunge: the
	// bot's first run lunged at every swing from 4 m and mostly missed, 180 starts a minute for 7 hits)
	const bool bFarPunish = bCounter || (Tokens && Tokens->IsOpening());
	const bool bPunish = bUnleashed && !bBoss && !bHeldBack && (bFarPunish ? Dist <= LGCore::Difficulty::PunishReach : bWhiff && Dist <= 2.15f);
	if (bPunish && bFarPunish && Plan != ELGFoePlan::Lunge && Dist > 2.15f) Plan = ELGFoePlan::Lunge;
	// (where the fight sets a pace, those who wait stand further out than the two who strike)
	const bool bPaced = !bBoss && Tokens && Tokens->Paced();
	const float Ring = static_cast<float>(LGCore::RingRadius(FoeId) + (bPaced ? LGCore::WaitRingOut : 0.0)) - (bAggro ? LGCore::Difficulty::AggroRingIn : 0.f);
	const float Reach = bHeldBack ? FMath::Max(3.5f, static_cast<float>(LGCore::RingRadius(FoeId))) : bBoss ? 2.1f * BossReachScale() : bHolder ? (Plan == ELGFoePlan::Lunge ? 3.9f : 1.95f) : Ring;
	const FVector U = ToArin.GetSafeNormal();
	FVector Want = FVector::ZeroVector; // m/s
	if ((bHolder && !bHeldBack) || Dist > 5.5f)
	{
		// the holder closes to just inside its strike distance; from further than 6 m raiders charge in at a run
		// (a boss closes to inside his own reach. He stopped 0.25 m outside it, and his blow needs Dist <= Reach: a
		// player who stood still at that distance was never attacked by the later bosses; Veyr's stand-off sweep hid it)
		if (Dist > (bHolder && !bBoss ? (Plan == ELGFoePlan::Lunge ? 4.1f : 2.15f) - 0.1f : bBoss && Aggro() ? Reach - 0.3f : Reach + 0.25f))
			Want = Kind == ELGFoeKind::Mardun && MardunFightOn() ? U * LGCore::MardunFight::ChaseSpeed(Dist, LGCore::MardunFight::PhaseFor(GetHealthFraction())) // (r2: a walk, a stride, a charge)
				: U * LGCore::Difficulty::ChaseMps(bBoss ? 2.4f : bHolder && Dist < 4.5f ? 4.2f : Dist > 6.f ? 5.4f : 3.1f, Mode, bUnleashed);
	}
	else Want = U * FMath::Clamp((Dist - Reach) * 2.5f, -2.4f, 3.1f); // on the ring: a spring toward this foe's radius
	if (bPaced && !bHeldBack && Dist < 5.5f && Hero)
	{
		// (LGCore::WaitDrift): in a fight with a pace of its own whoever waits his turn does it on the move, where the lens
		// sees him and apart from the others; the two whose turn it is come in from there too, never out of Arin's back
		const FVector C = Hero->GetActorLocation();
		auto Angle = [&C](const AActor* Who) { return FMath::Atan2(Who->GetActorLocation().Y - C.Y, Who->GetActorLocation().X - C.X); };
		std::vector<double> Others;
		for (const ALGEnemy* O : Tokens->GetAlive()) if (O != this) Others.push_back(Angle(O));
		const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0);
		StrafeTimer -= Dt;
		if (StrafeTimer <= 0.f || FMath::IsNearlyZero(Strafe))
		{
			StrafeTimer = 1.6f + FMath::FRand() * 1.8f;
			Strafe = FMath::FRand() < 0.5f ? 1.f : -1.f;
		}
		double Side = bHolder ? 0.0 : FMath::Sign(Strafe) * LGCore::WaitStrafe;
		Want += FVector(U.Y, -U.X, 0.f) * LGCore::WaitDrift(Angle(this), PCM ? FMath::DegreesToRadians(PCM->GetCameraRotation().Yaw) : Angle(this), Others, Side);
		if (!bHolder) Strafe = static_cast<float>(Side);
	}
	// (lg.FoeAggro 2): nobody circles. Closing in, a foe slides round Arin away from any neighbour closer than ~100
	// degrees, so the group surrounds and flanks him instead of queuing in front
	else if (bUnleashed && !bBoss && bHolder && !bHeldBack && Dist < 4.5f && Tokens && Hero)
	{
		const float Mine = FMath::Atan2(GetActorLocation().Y - Hero->GetActorLocation().Y, GetActorLocation().X - Hero->GetActorLocation().X);
		float S = 0.f;
		for (const ALGEnemy* O : Tokens->GetAlive())
		{
			if (O == this || O->IsBoss()) continue;
			const float Theirs = FMath::Atan2(O->GetActorLocation().Y - Hero->GetActorLocation().Y, O->GetActorLocation().X - Hero->GetActorLocation().X);
			const float Da = FMath::FindDeltaAngleRadians(Mine, Theirs);
			if (SpreadOn()) S += LGCore::FoeBrain::SlideApart(Da, FoeId, O->GetFoeId()); // (lg.FoeSpread: the old line below drew them together)
			else if (FMath::Abs(Da) < 1.75f) S -= (Da == 0.f ? ((FoeId % 2) ? 1.f : -1.f) : FMath::Sign(Da)) * (1.75f - FMath::Abs(Da)) * 1.4f;
		}
		Want += FVector(-U.Y, U.X, 0.f) * FMath::Clamp(S, -1.7f, 1.7f);
	}
	else if (!bBoss && (!bHolder || bHeldBack) && Dist < 5.5f && Tokens)
	{
		// circle round the ring, drifting away from any neighbour closer than ~100 degrees
		StrafeTimer -= Dt;
		if (StrafeTimer <= 0.f)
		{
			// (lg.FoeAggro: half the circling speed and fewer turns: waiting foes read as stalking, not dancing)
			const float Mag = bAggro ? LGCore::Difficulty::AggroStrafe : 0.7f;
			Strafe = ((FoeId % 2) ? 1.f : -1.f) * (FMath::FRand() < 0.7f ? Mag : -Mag);
			StrafeTimer = bAggro ? 2.5f + FMath::FRand() * 2.f : 1.4f + FMath::FRand() * 1.6f;
		}
		const ALGCharacter* A = Arin();
		const float Mine = FMath::Atan2(GetActorLocation().Y - A->GetActorLocation().Y, GetActorLocation().X - A->GetActorLocation().X);
		float S = Strafe, Less = 360.f, More = 360.f; // (to the next one, either way round Arin, degrees)
		for (const ALGEnemy* O : Tokens->GetAlive())
		{
			if (O == this || O->IsBoss()) continue;
			const float Theirs = FMath::Atan2(O->GetActorLocation().Y - A->GetActorLocation().Y, O->GetActorLocation().X - A->GetActorLocation().X);
			const float Da = FMath::FindDeltaAngleRadians(Mine, Theirs);
			float& Gap = Da < 0.f || (Da == 0.f && FoeId > O->GetFoeId()) ? Less : More;
			Gap = FMath::Min(Gap, FMath::RadiansToDegrees(FMath::Abs(Da)));
			if (SpreadOn()) S += LGCore::FoeBrain::SlideApart(Da, FoeId, O->GetFoeId());
			else if (FMath::Abs(Da) < 1.75f) S -= FMath::Sign(Da) * (1.75f - FMath::Abs(Da)) * 1.4f;
		}
		S = FMath::Clamp(S, -1.7f, 1.7f);
		// (LGFoePose.h, LessonPace): held back by the practice they drifted at 0.35 m/s, treading on the spot. They pace to
		// and fro before him, crouched, and stop with the blade low before they turn; if Arin comes at one he gives ground
		if (bHeldBack && Rule(LGCore::FoeBrain::Openings))
		{
			const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0);
			const bool bStood = Paces.bStop;
			S = Paces.Step(Dt, FoeId, PCM ? FMath::FindDeltaAngleDegrees(PCM->GetCameraRotation().Yaw, FMath::RadiansToDegrees(Mine)) : 0.f, Less, More);
			if (Paces.bStop && Dist > Reach - 0.5f)
			{
				Want = FVector::ZeroVector;
				if (!bStood) ShowPose(LGCore::FoePose::EMoment::Stop, LGCore::FoePose::LessonPace::StopS);
			}
		}
		Want += FVector(-U.Y, U.X, 0.f) * S;
	}
	// (LGFoeMind.cpp): its turn has not come: to Arin's flank, never still
	if (bHolder && !bHeldBack) MindChase(Dt, Dist, U, Want);
	// (LGCore/LGFoeLedge.h, lg.FoeLedge): a ledge between them, and it is his turn: he gives ground, looks for a leap to him, and
	// begins no blow while it holds
	const bool bLedge = bHolder && !bHeldBack && (LedgeHolds() || AsideLeft > 0.f);
	if (bHolder && !bHeldBack && Ledge.Leaps() && LeapToArin()) return;
	if (bLedge) Want = LedgeStand(Dist, U);
	if (AsideLeft > 0.f) Want = AsideWant(); // (nobody reaches Arin: he goes round)
	if (GuardStands()) Want = FVector::ZeroVector; // (he takes the blow standing, LGFoeBody.cpp)
	// v0.4: round an obstacle (an ice block, a rock; the foes walk straight, there is no navmesh): held to under a
	// quarter of the speed it wants for 0.6 s, it slides off 70 degrees to one side for a second, the other side the
	// next time (in the packaged Part 1 run a Drowned stayed wedged on a gorge ice block for the whole fight)
	const float Wanted = Want.Size();
	BlockedFor = Wanted > 1.f && GetVelocity().Size2D() / 100.f < Wanted * 0.25f ? BlockedFor + Dt : 0.f;
	if (BlockedFor > 0.6f) { BlockedFor = 0.f; DetourLeft = 1.f; DetourSign = -DetourSign; }
	if (DetourLeft > 0.f) { DetourLeft -= Dt; Want = Want.RotateAngleAxis(70.f * DetourSign, FVector::UpVector); }
	if (Mount) Want = Want.GetClampedToMaxSize(LGCore::Drumback::GuardChaseMps);
	const float Speed = Want.Size();
	// (148): a foe that wants to move lets its ready stance go. The stance's montage held the body where it stood:
	// a raider that settled in front of him and was left out of reach when he stepped away stood there for good in its
	// idle (the Ashguard's raises its sword), never closing in and never striking (a 10.95" tablet and iPhone)
	static const TAutoConsoleVariable<int32> CVarFoeStanceLetGo(TEXT("lg.FoeStanceLetGo"), 1, TEXT("A chasing foe that wants to move lets its ready stance go (0 = only once its body moves, as in build 147: for a before and after)"));
	bWantsMove = Speed > 0.3f && CVarFoeStanceLetGo.GetValueOnGameThread() != 0;
	if (bWantsMove && LGAnim::IsPlaying(this, TEXT("Foe_Ready"))) LGAnim::Stop(this, TEXT("Foe_Ready"), 0.2f);
	// (LGFoePose.h, Prowls): whoever waits near him or comes on slowly goes crouched
	const bool bCreeps = Rule(LGCore::FoeBrain::Openings) && Creeps.Step(LGCore::FoePose::Prowls(BrainKind(), Speed, Dist, bHeldBack), Speed, Dt);
	if (bCreeps != bProwls) { bProwls = bCreeps; LGMotion::SetProwl(this, bCreeps); }
	if (Speed > 0.05f)
	{
		GetCharacterMovement()->MaxWalkSpeed = Speed * 100.f;
		AddMovementInput(Want / Speed, 1.f);
	}
	// a boss that has waited 2.5 s (1.5 s on Godslayer) in reach
	// of a step starts his blow from up to 1.5 m beyond his reach and closes in as it lands (bCloseIn, TickStrike)
	const float BossReach = 2.1f * BossReachScale(), ReachOut = MindReachOut(Dist); // (rule 4: a blow chosen for this distance starts from it)
	// (lg.FoeAggro 2: after 1.5 s, 0.8 s on Godslayer)
	const bool bGodslayer = Mode == LGCore::Difficulty::EMode::Godslayer;
	const bool bBossPress = bBoss && Aggro() && (IdleTime > (bUnleashed ? (bGodslayer ? 0.8f : 1.5f) : bGodslayer ? 1.5f : 2.5f) || (bUnleashed && bCounter));
	bCloseIn = false;
	bPunishing = bPunish;
	if (bHolder && !bLedge && Dist <= (bBoss ? FMath::Max(ReachOut, BossReach + (bBossPress ? 1.5f : 0.f)) : Plan == ELGFoePlan::Lunge ? 4.1f : 2.15f) && Tokens && Tokens->CanStartAttack(this) && StartKindAttack(Dist))
	{
		bCloseIn = bBoss && Dist > BossReach && ReachOut <= 0.f;
		IdleTime = 0.f;
		Plan = ELGFoePlan::None;
		if (bPunish) { ++GPunishes; UE_LOG(LogLastGod, Log, TEXT("FoeDefence: %s counter at frame %llu (game %.2f s)"), *GetName(), (unsigned long long)GFrameCounter, GetWorld()->GetTimeSeconds()); }
		bCounter = false;
	}
	// Veyr picks from his phase's attacks (a stand-off draws the sweep, phase 3 opens with the howl)
	else if (Kind == ELGFoeKind::Veyr && VeyrPhased() && bHolder && Tokens && Tokens->CanStartAttack(this))
	{
		if (WantsVeyrAttack(Dist))
		{
			IdleTime = 0.f;
			Plan = ELGFoePlan::None;
			StartVeyrAttack(Dist);
		}
	}
	// a lunge at a player kept just out of reach (VeyrTuning.LungeReach; 0 = none: tried for Veyr and too hard)
	else if (bHolder && !bLedge && Tokens && Tokens->CanStartAttack(this) && (bIntercept || Dist <= (bBoss ? 2.1f * BossReachScale() : Plan == ELGFoePlan::Lunge ? 4.1f : 2.15f)
		|| (VeyrHard(this) && LGCore::VeyrTuningFor(Phase, true).LungeReach > 0.f && Dist <= 2.1f * BossReachScale() + LGCore::VeyrTuningFor(Phase, true).LungeReach && IdleTime > LGCore::VeyrTuningFor(Phase, true).LungeAfter)))
	{
		const bool bVeyrLunge = VeyrHard(this) && Dist > 2.1f * BossReachScale();
		IdleTime = 0.f;
		KindAttack = NAME_None; // a plain strike never runs a stale kind strike
		bLunge = Plan == ELGFoePlan::Lunge || bVeyrLunge;
		// (lg.FoeAggro 2: a combo strings 1 to 3 more blows by mode, LGCore::Difficulty::ComboBlows)
		ComboLeft = Plan == ELGFoePlan::Combo ? (bUnleashed ? LGCore::Difficulty::ComboBlows(Mode, FMath::FRand()) : 1) : 0;
		if (Rule(LGCore::FoeBrain::Turns)) ComboLeft = LGCore::FoeBrain::StringBlows(Mode, Tokens->AliveNow(), ComboLeft); // (no strings out of a crowd)
		Plan = ELGFoePlan::None;
		WindupDuration = bBoss ? LGCore::VeyrTuningFor(Phase, VeyrHard(this)).Windup : bLunge ? 0.8f : 0.85f;
		// a punish winds up quicker; otherwise a regular foe sometimes holds its swing a beat (a delayed swing)
		if (bUnleashed && !bBoss) WindupDuration = bPunish ? WindupDuration * LGCore::Difficulty::PunishWindup : FMath::FRand() < LGCore::Difficulty::DelayedSwingChance(Mode) ? WindupDuration + LGCore::Difficulty::DelayedSwingExtra : WindupDuration;
		if (bUnleashed && !bBoss && Rule(LGCore::FoeBrain::Turns)) WindupDuration = bLunge ? 0.8f : 0.85f; // (the book sets its rhythm: no rushed punish, no blind delay)
		if (bPunish) { ++GPunishes; UE_LOG(LogLastGod, Log, TEXT("FoeDefence: %s counter at frame %llu (game %.2f s)"), *GetName(), (unsigned long long)GFrameCounter, GetWorld()->GetTimeSeconds()); }
		bCounter = false;
		// (the heavy is known before the windup starts, so its tell is the heavy one)
		++Swings;
		bHeavy = bBoss && Phase == 2 && Swings % 3 == 0;
		// in his second half Veyr follows one swing in three with a quick second blow (not the shockwave)
		if (VeyrHard(this) && LGCore::VeyrTuningFor(Phase, true).bFollowUp && !bHeavy && Swings % 3 == 2) ComboLeft = 1;
		// on Godslayer every boss follows one plain swing in three with that quick second blow
		else if (bBoss && !bHeavy && Swings % 3 == 2 && LGCore::Difficulty::BossFollowUp(ULGSaveSubsystem::Difficulty(this))) ComboLeft = 1;
		// v2: a Rimeshell is a slow brute while its shell holds: a longer wind-up, single blows
		if (Shell.Intact()) { WindupDuration *= 1.35f; ComboLeft = 0; }
		if (const float Salt = LGCoastFoe::Slow(this); Salt > 1.f) { WindupDuration *= Salt; ComboLeft = 0; }
		SetState(ELGFoeState::Windup, WindupDuration);
		AttackTime = 0.f;
		bHit = false;
		PlaySwing(bHeavy ? TEXT("Foe_Heavy") : TEXT("Foe_Strike"), MindClip((bHeavy ? 0.65f : 0.32f) + 0.6f));
	}
}

void ALGEnemy::TickStrike(float Dt, float Dist)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	// (a boss's blow started from beyond his reach closes the gap in its first 0.3 s)
	if (bCloseIn && AttackTime < 0.3f && Dist > 1.8f) AddActorWorldOffset((A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 650.f * Dt, true);
	if (!KindAttack.IsNone()) { TickKindStrike(Dt, Dist); return; }
	if (Kind == ELGFoeKind::Veyr && VeyrPhased() && TickVeyrStrike(Dt, Dist)) return;
	// a lunge covers the gap in the first quarter second of its strike
	if (bLunge && AttackTime < 0.24f && Dist > 1.35f)
		AddActorWorldOffset((A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 900.f * Dt, true);
	if (!bHit && AttackTime >= (bLunge ? 0.18f : 0.06f))
	{
		bHit = true;
		// a blow passes under Arin if he is a metre up; the shockwave is jumped at half a metre (and cannot be blocked)
		const float Lift = A->GetHeightAboveGround();
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		if (bHeavy)
		{
			if (Dist < 5.f && Lift < 0.45f) A->ReceiveEnemyHit(this, LGCore::VeyrTuningFor(Phase, VeyrHard(this)).HeavyDamage, true);
		}
		else
		{
			const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, (A->GetActorLocation() - GetActorLocation()).Rotation().Yaw));
			if (Dist < 2.8f * BossReachScale() && Lift < 1.f && Off < FMath::RadiansToDegrees(1.2f) && !LedgeHolds())
			{
				// the opening village fight (sword only, no fire yet) hits softer than the hunter
				const float Damage = IsBoss() ? LGCore::VeyrTuningFor(Phase, VeyrHard(this)).Damage : (Mode && Mode->GetStage() == ELGStage::Attack ? 10.f : 14.f);
				A->ReceiveEnemyHit(this, Damage, false);
			}
		}
	}
	// (where the fight sets a pace, a string ends early rather than come on top of another's blow)
	if (Timer <= 0.f && ComboLeft > 0)
		if (const ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>(); Tokens && !Tokens->MayGoOn(this)) ComboLeft = 0;
	// (rule 1: the next blow only with Arin in reach and a place for it in the book, or the string ends here)
	if (Timer <= 0.f && ComboLeft > 0 && !MindString(Dist, VeyrHard(this) ? LGCore::Difficulty::BossFollowUpWindup : 0.42f, false)) ComboLeft = 0;
	if (Timer <= 0.f && ComboLeft > 0)
	{
		// the second blow of a combo: a short, readable re-telegraph
		--ComboLeft;
		// (the string's blows, for Tools/foe_gate.py's strings_per_attack)
		if (IsBoss()) UE_LOG(LogLastGod, Log, TEXT("FoeString: %s blow %d (%d more) at %.2f s"), *GetName(), ++StringBlow, ComboLeft, GetWorld()->GetTimeSeconds());
		bLunge = false;
		// (Veyr's follow-up is a little slower to read than a raider's: 0.55 s)
		// (Godslayer's boss follow-up reads as Veyr's does)
		WindupDuration = VeyrHard(this) || (IsBoss() && LGCore::Difficulty::BossFollowUp(ULGSaveSubsystem::Difficulty(this))) ? LGCore::Difficulty::BossFollowUpWindup : 0.42f;
		SetState(ELGFoeState::Windup, WindupDuration);
		AttackTime = 0.f;
		bHit = false;
		PlaySwing(TEXT("Foe_Strike"), MindClip(0.32f + 0.6f));
	}
	else if (Timer <= 0.f)
	{
		// a perfect dodge leaves the attacker open for longer
		RecoverDuration = (IsBoss() ? LGCore::VeyrTuningFor(Phase, VeyrHard(this)).Recover : 1.05f) + (bPunished ? 0.45f : 0.f) + (Shell.Intact() ? 0.6f : 0.f) + LGCoastFoe::Sticks(this);
		bPunished = false;
		if (ULGAttackTokenSubsystem* Tokens = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tokens->OnStrikeFinished(IsBoss());
		SetState(ELGFoeState::Recover, RecoverDuration);
		AttackTime = 0.f;
		ShowRest(); // (LGFoeBody.cpp)
	}
}

void ALGEnemy::AddLantern()
{
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Iron = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_EnvIron.MI_EnvIron"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_LanternGlow.M_LanternGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Cyl || !Ball || !Glow) return;
	// hung at the left hip: placed from the pelvis in the spawn pose, then carried by it
	const FVector Hip = GetMesh()->GetSocketLocation(TEXT("pelvis"));
	const FVector At = Hip - GetActorRightVector() * 30.f - FVector(0, 0, 14.f) + GetActorForwardVector() * 4.f;
	USceneComponent* Root = NewObject<USceneComponent>(this, TEXT("Lantern"));
	Root->SetupAttachment(GetMesh(), TEXT("pelvis"));
	Root->RegisterComponent();
	Root->SetWorldLocationAndRotation(At, GetActorRotation());
	auto Part = [&](UStaticMesh* M, UMaterialInterface* Mat, const FVector& Rel, const FVector& Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(M);
		if (Mat) C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetupAttachment(Root);
		C->RegisterComponent();
		C->SetRelativeLocationAndRotation(Rel, FRotator::ZeroRotator);
		C->SetRelativeScale3D(Scale);
		C->LightingChannels.bChannel1 = true;
		return C;
	};
	// the basic cylinder is 100 cm tall, centred: caps, four bars, a ring, the flame
	Part(Cyl, Iron, FVector(0, 0, 11.f), FVector(0.15f, 0.15f, 0.025f));
	Part(Cyl, Iron, FVector(0, 0, -11.f), FVector(0.17f, 0.17f, 0.03f));
	for (int32 I = 0; I < 4; ++I)
	{
		const float Ang = I * HALF_PI + 0.785f;
		Part(Cyl, Iron, FVector(FMath::Cos(Ang) * 6.5f, FMath::Sin(Ang) * 6.5f, 0.f), FVector(0.014f, 0.014f, 0.22f));
	}
	Part(Cyl, Iron, FVector(0, 0, 15.f), FVector(0.03f, 0.03f, 0.07f));
	LanternFlame = Part(Ball, Glow, FVector(0, 0, -1.f), FVector(0.075f, 0.075f, 0.11f));
	// (COMBAT-DEPTH-REPORT 4.5): no light of its own; the flame's emissive carries the bright and dim
	if (R36Lights())
	{
		LanternMid = LanternFlame->CreateDynamicMaterialInstance(0);
		SetLanternGlow(LanternCandelas);
		return;
	}
	UPointLightComponent* L = NewObject<UPointLightComponent>(this);
	L->SetupAttachment(Root);
	L->RegisterComponent();
	L->SetRelativeLocation(FVector(0, 0, 0));
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(LanternCandelas);
	L->SetLightColor(FLinearColor(0.55f, 0.8f, 1.f));
	L->SetAttenuationRadius(240.f);
	L->SetSourceRadius(6.f);
	L->SetCastShadows(false);
	LanternLight = L;
}

// the lantern's glow in place of its light: the light's candelas (1.1 at rest, 2.75 lit, up to 18 raised for a
// throw, 0 snuffed) scale the flame's emissive about its built colour (M_LanternGlow's Glow, 1.4 / 3.2 / 4.2)
void ALGEnemy::SetLanternGlow(float Candelas)
{
	if (LanternLight) LanternLight->SetIntensity(Candelas);
	if (LanternMid)
	{
		const float K = Candelas <= 0.f ? 0.04f : FMath::Clamp(0.55f + Candelas / 2.75f * 0.45f, 0.4f, 4.f);
		LanternMid->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.4f, 3.2f, 4.2f) * K);
	}
}

FVector ALGEnemy::LanternAt() const
{
	if (LanternLight) return LanternLight->GetComponentLocation();
	if (LanternFlame) return LanternFlame->GetComponentLocation();
	return GetActorLocation() + FVector(0, 0, 60.f);
}

// ---------------------------------------------------------------- the boss's signature move at its first meeting
FName ALGEnemy::SignatureMove() const
{
	switch (Kind)
	{
	case ELGFoeKind::Veyr: return TEXT("heavy");
	case ELGFoeKind::Mardun: return TEXT("wave");
	case ELGFoeKind::Thornwarden: return TEXT("thorns");
	default: return NAME_None;
	}
}

bool ALGEnemy::TickSignature(float Dt)
{
	if (!R37Scenes() || !IsBoss() || IsDead()) return false;
	ALGCharacter* A = Arin();
	if (!A) return false;
	static TSet<uint8> Shown; // (once per boss per session: a retry goes straight to the fight)
	if (SignatureLeft <= 0.f)
	{
		bSignatureComing = false;
		if (bSignatureTried) return false;
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		const ALGChapterDirector* D = Mode ? Mode->GetDirector() : nullptr;
		// after the intro's own scene, when the fight would start: Arin free, within 45 m
		if (A->IsCinematic() || (D && D->InCutscene()) || FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) > 4500.f) return false;
		// (and the boss itself on its feet for 0.6 s: Mardun's reveal began while he still rose through the ice, the lens
		// filming the ice over him; not rising, not under, not falling, walking, seen)
		const bool bSteady = RiseLeft <= 0.f && SubmergeLeft <= 0.f && !bAir && GetCharacterMovement()->MovementMode == MOVE_Walking
			&& !GetCharacterMovement()->IsFalling() && GetMesh()->IsVisible() && !GetMesh()->bHiddenInGame
			&& (!BossSeenOn() || (!IsHidden() && !InBossMove())); // (a vanish hides the actor, not its mesh)
		SignatureSteady = bSteady ? SignatureSteady + Dt : 0.f;
		bSignatureComing = bSteady && !Shown.Contains(static_cast<uint8>(Kind)) && !SignatureMove().IsNone();
		if (SignatureSteady < 0.6f) return false;
		bSignatureTried = true;
		if (Shown.Contains(static_cast<uint8>(Kind)) || SignatureMove().IsNone()) return false;
		Shown.Add(static_cast<uint8>(Kind));
		SignatureLeft = 3.f;
		SignatureClock = 0.f;
		bSignatureStruck = false;
		A->SetCinematic(true);
		const FString What = SignatureMove().ToString();
		const FString Own = FString(TEXT("Foe_")) + What.Left(1).ToUpper() + What.Mid(1);
		if (LGAnim::Play(this, FName(*Own), 2.3f) <= 0.f) LGAnim::Play(this, TEXT("Foe_Heavy"), 2.3f);
		SetTell(1.f, TellColor);
		if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(3.6f);
		UE_LOG(LogLastGod, Log, TEXT("BossSignature: %s shows its %s (%s)"), *GetName(), *What, *Own);
	}
	SignatureClock += Dt;
	SignatureLeft -= Dt;
	// facing Arin through the move
	FVector To = A->GetActorLocation() - GetActorLocation();
	To.Z = 0.f;
	if (!To.IsNearlyZero()) SetActorRotation(FMath::RInterpTo(GetActorRotation(), To.Rotation(), Dt, 4.f));
	if (!bSignatureStruck && SignatureClock >= 1.25f)
	{
		bSignatureStruck = true;
		const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>()) FX->Spawn(TEXT("shockwave"), Feet + GetActorForwardVector() * 120.f, GetActorRotation(), 1.f, FMath::Clamp(GetActorScale3D().Z, 1.f, 3.f));
		LGAudio::Play(this, Feet, { TEXT("burst") }, 0.9f, 0.8f);
	}
	if (SignatureLeft <= 0.f)
	{
		SignatureLeft = 0.f;
		SetTell(0.f, TellColor);
		A->SetCinematic(false);
		// (Veyr's clock had begun 0.6 s before this scene: his first leap counts from here, as on a retry)
		if (Kind == ELGFoeKind::Veyr && VeyrFairOn()) BossMovesState.PowerReady = GetWorld()->GetTimeSeconds() + LGCore::VeyrFight::FirstLeap(LGHelp::For(this));
		// (and so does the wait before his first swing: it had run out during the scene, and he struck 1.7 s after it)
		if (Kind == ELGFoeKind::Veyr && VeyrFair(this))
			if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(LGCore::VeyrFight::FirstSwing);
		UE_LOG(LogLastGod, Log, TEXT("BossSignature: %s done, the fight starts"), *GetName());
		return false;
	}
	return true;
}

void ALGEnemy::TakeBodyAway()
{
	if (!bBodyLies || !IsDead() || bCorpseGone) return;
	bCorpseGone = true;
	ALGBurnFlame::EndOn(GetMesh());
	if (Look) Look->Extinguish();
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s taken away by his fight at +%.2f s"), *GetName(), DeathTime);
}

void ALGEnemy::CutFinishFx()
{
	// (a boss keeps his finish through his own last scene; a regular foe's attached flame goes out and stays out, its
	// finish otherwise runs on: its burst count and the ground pull untouched)
	// (night-1218: a foe beaten into a last scene of his own, the Raincaller Captain, is played on by the scene's own figure
	// of him, who stands and speaks: his fight body leaves as the scene starts. Held through it, as a boss's is, it lay
	// pulled into the ground to its helmet for the scene's 28 s, the lens found it for his second line, and it burned to
	// ash under the chapter's card; capture n18l-captain)
	if (bLastSceneOverride && !IsBoss())
	{
		if (bCorpseGone) return;
		bCorpseGone = true;
		bFinishQuiet = true;
		ALGBurnFlame::EndOn(GetMesh());
		for (UNiagaraComponent* N : FinishAttached) if (N) N->Deactivate();
		FinishAttached.Reset();
		if (Look) Look->Extinguish();
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s leaves for his last scene at +%.2f s"), *GetName(), DeathTime);
		return;
	}
	if (!LGCore::FoeFinish::SceneQuiets(HoldsForScene()) || bFinishQuiet) return;
	bFinishQuiet = true;
	ALGBurnFlame::EndOn(GetMesh());
	for (UNiagaraComponent* N : FinishAttached) if (N) N->Deactivate();
	FinishAttached.Reset();
	if (Look) Look->Extinguish();
	UE_LOG(LogLastGod, Log, TEXT("LGEnemy %s finish quieted for a scene at +%.2f s"), *GetName(), DeathTime);
}
