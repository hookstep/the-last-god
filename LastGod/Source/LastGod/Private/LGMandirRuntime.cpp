// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "LGMandirRuntime.h"
#include "LGTempleWords.h"
#include "LGSolid.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGChapter.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEnemy.h"
#include "LGEventsRuntime.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHUD.h"
#include "LGMenu.h"
#include "LGMusic.h"
#include "LGSave.h"
#include "Misc/PackageName.h"
#include "LGTetherComponent.h"
#include "LGTouch.h"
#include "LGTypes.h"
#include "AudioDevice.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/Image.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace LGM = LGCore::Mandir;
namespace MP = LGCore::Mandir::Plan;

static TAutoConsoleVariable<int32> CVarMandir(TEXT("lg.Mandir"), 1, TEXT("The mandir as a played scene (LGMandirRuntime.h): the Vishnu mandir behind Chapter One's old shrine after Veyr, the Mahadev sthan in the village. 0: the shrine as 1.0.48, the film included"));

// the voice beyond the fire, after he bows to Vishnu: Vishnu's own. A take of its own, a deep, calm, older man's voice
// that no one else in the story has. 1.0.50 (C1-F2): words of his own
static const TCHAR* LinePath = TEXT("/Game/Audio/Voice/mandir_vishnu_01.mandir_vishnu_01");
static const TCHAR* LineWords = TEXT("Do not grieve, Arin. Your father is alive. Let the fire lead you to him.");
// a breath after the take before the lens comes back
static constexpr float LineTail = 1.0f;
// his "Pranam, Prabhu" (the darshan's 1.0.46 take, LGCore::Darshan::Line; the darshan stands down while the
// mandir is in the map, so it was never said here): on the threshold's kneel, the blades laid, once in a laying; its words
// for Darshan::Line::SubtitleSeconds, in Latin letters (the mandir's canvas face has no Devanagari)
static const TCHAR* PranamWords = TEXT("Pranam, Prabhu");

static TAutoConsoleVariable<float> CVarDarshanLight(TEXT("lg.DarshanLight"), 520.f, TEXT("1.0.50: in the hall of the Vishnu mandir a tray of lamps' light on the murti's face, in candelas. It is the scene's one moving light, taken from the seventh flame outside while he is in there. 0: it stays out there, as in 1.0.49"), ECVF_Default);

static TAutoConsoleVariable<float> CVarDarshanWide(TEXT("lg.DarshanWide"), MP::FaceLightWideCm, TEXT("1.0.50: how wide that light is, cm: on the polished black stone a point's gleam is one spot, a wide one's shows the face"), ECVF_Default);

static TAutoConsoleVariable<int32> CVarTempleWords(TEXT("lg.TempleWords"), 1, TEXT("1.0.50: the words said in the Vishnu mandir (his Pranam, the sentence after the bow) as every other subtitle: large, on the dark plate, in Hindi on a Hindi device, and not over his head. 0: small English letters across him, as in 1.0.49"), ECVF_Default);

bool ULGMandir::SwitchOn() { return CVarMandir.GetValueOnGameThread() != 0; }

const TCHAR* ULGMandir::LineVoiceName() { return TEXT("mandir_vishnu_01"); }
const TCHAR* ULGMandir::EndingVoiceName() { return TEXT("ending_02"); }

UWorld* ULGMandir::GetWorld() const
{
	return Mode.IsValid() ? Mode->GetWorld() : nullptr;
}

ALGCharacter* ULGMandir::Arin() const
{
	return Mode.IsValid() ? Mode->GetArin() : nullptr;
}

FVector ULGMandir::Ue(const LGM::FPoint& P) const
{
	return LG::FromJs(P.X, P.Y, P.Z);
}

AActor* ULGMandir::Tagged(const TCHAR* Tag) const
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	const FName Name(Tag);
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->Tags.Contains(Name)) return *It;
	return nullptr;
}

double ULGMandir::GroundJs(double X, double Z) const
{
	UWorld* W = GetWorld();
	if (!W) return 0.0;
	const FVector At = LG::FromJs(X, 0.0, Z);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LGMandirGround), true, Arin());
	if (W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000.0), At - FVector(0, 0, 3000.0), ECC_Visibility, Q)) return Hit.ImpactPoint.Z / 100.0;
	return 0.0;
}

namespace
{
	UPointLightComponent* LightOf(AActor* A)
	{
		return A ? A->FindComponentByClass<UPointLightComponent>() : nullptr;
	}
	void Show(AActor* A, bool bShow)
	{
		if (A && A->IsHidden() == bShow) A->SetActorHiddenInGame(!bShow);
	}
	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	// the candelas of the scene's two lights (judged on captures: a ~10 lux night sun; the stone's own glow from
	// MPC_Mandir does most of the work)
	constexpr float LightAPeak = 60.f, LightARest = 16.f, LightBOpen = 36.f;
}

bool ULGMandir::Init(ALGGameMode* InMode)
{
	Mode = InMode;
	UWorld* W = GetWorld();
	if (!W) return false;
	Flames.SetNum(LGM::NumLamps);
	FlameLights.SetNum(LGM::NumLamps);
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		AActor* A = *It;
		for (const FName& T : A->Tags)
		{
			const FString S = T.ToString();
			if (S.StartsWith(TEXT("MandirFlameLight")))
			{
				const int32 I = FCString::Atoi(*S.RightChop(16));
				if (I >= 0 && I < LGM::NumLamps) FlameLights[I] = A;
			}
			else if (S.StartsWith(TEXT("MandirRowFlame")))
			{
				const int32 I = FCString::Atoi(*S.RightChop(14));
				if (I >= 0 && I < LGM::NumLamps) RowFlames.Add({ I, A });
			}
			else if (S.StartsWith(TEXT("MandirFlame")))
			{
				const int32 I = FCString::Atoi(*S.RightChop(11));
				if (I >= 0 && I < LGM::NumLamps) Flames[I] = A;
			}
			else if (S == TEXT("MandirBell")) Bell = A;
			else if (S == TEXT("MandirDoorL")) DoorL = A;
			else if (S == TEXT("MandirDoorR")) DoorR = A;
			else if (S == TEXT("MandirDoorBlock")) DoorBlock = A;
			else if (S == TEXT("MandirLightA")) LightA = A;
			else if (S == TEXT("MandirLightB")) LightB = A;
			else if (S == TEXT("MandirDiyaDown")) DiyaDown = A;
			else if (S == TEXT("MandirDiyaDownFlame")) DiyaDownFlame = A;
			else if (S == TEXT("MandirDiyaHand")) DiyaHand = A;
			else if (S == TEXT("MandirDiyaHandFlame")) DiyaHandFlame = A;
			else if (S == TEXT("SthanMurti")) SthanMurti = A;
			else if (S == TEXT("MandirMurti")) MurtiB = A;
			else FindCourtPiece(S, A);
		}
	}
	bMandir = Bell.IsValid() && DoorL.IsValid() && DoorR.IsValid();
	for (const TWeakObjectPtr<AActor>& F : Flames) bMandir = bMandir && F.IsValid();
	// murtis side by side (the comparison build): -devSthanMurti=<name>, else the first by name, shown
	if (!SthanMurti.IsValid() && SthanVariants.Num() > 0)
	{
		FString Pick;
		FParse::Value(LGLaunch::Line(), TEXT("devSthanMurti="), Pick);
		if (Pick.IsEmpty() || !ShowSthanVariant(Pick)) ShowSthanVariant(SthanVariantNames()[0]);
	}
	bSthan = SthanMurti.IsValid();
	if (!bMandir && !bSthan) return false;
	if (bMandir)
	{
		BellRot0 = Bell->GetActorRotation();
		DoorLRot0 = DoorL->GetActorRotation();
		DoorRRot0 = DoorR->GetActorRotation();
		for (const TWeakObjectPtr<AActor>& F : Flames) FlameScale.Add(F->GetActorScale3D());
		Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Mandir/MPC_Mandir.MPC_Mandir"));
		LineSound = LoadObject<USoundBase>(nullptr, LinePath);
		// the voice line's time is the take's own (and a breath); no take, no line: straight to the rewards
		Scene.VoiceSeconds = LineSound ? LineSound->GetDuration() + LineTail : 0.f;
		const FString Pranam = UTF8_TO_TCHAR(LGCore::Darshan::Line::Voice);
		PranamSound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Voice/%s.%s"), *Pranam, *Pranam));
		UE_LOG(LogLastGod, Log, TEXT("Mandir: the voice line %s (%s), his pranam %s (%s)"), *FString(LineVoiceName()), LineSound ? TEXT("found") : TEXT("missing: no line"),
			*Pranam, PranamSound ? TEXT("found") : TEXT("missing: words only"));
		for (AActor* L : { LightA.Get(), LightB.Get() })
			if (UPointLightComponent* P = LightOf(L)) { P->SetIntensityUnits(ELightUnits::Candelas); P->SetIntensity(0.f); }
		// (not the reach it has at the murti's face, should a second scene be made while it is there)
		if (const UPointLightComponent* P = LightOf(LightA.Get()); P && P->AttenuationRadius > MP::FaceLightReachM * 100.f + 1.f) LightAReachCm = P->AttenuationRadius;
		// each pillar's light: the level's intensity is its full one; dark until its lamp is lit
		for (const TWeakObjectPtr<AActor>& L : FlameLights)
		{
			UPointLightComponent* P = LightOf(L.Get());
			FlameLightFull.Add(P ? P->Intensity : 0.f);
			if (P) P->SetIntensity(0.f);
		}
		if (DoorBlock.IsValid()) DoorBlock->SetActorEnableCollision(true);
	}
	if (bSthan)
	{
		const double G = GroundJs(MP::SthanBowAt.X, MP::SthanBowAt.Z);
		if (G != 0.0) SthanGroundY = G;
	}
	UE_LOG(LogLastGod, Log, TEXT("Mandir: %s%s%s (voice %.2f s, MPC %s)"), bMandir ? TEXT("the Vishnu mandir") : TEXT(""), bMandir && bSthan ? TEXT(" and ") : TEXT(""),
		bSthan ? TEXT("the Mahadev sthan") : TEXT(""), Scene.VoiceSeconds, Collection ? TEXT("found") : TEXT("missing"));
	if (bMandir && ShivaOn()) TellShiva(); // (the court's level waits until Veyr has fallen)
	ApplyLamps(0.f);
	ApplyDoors();
	return true;
}

bool ULGMandir::MenuOpen() const
{
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	const ULGMenuWidget* M = Hud ? Hud->GetMenus() : nullptr;
	return (M && M->IsOpen()) || (Hud && Hud->IsLoadingGateUp());
}

bool ULGMandir::WriteAllowed() const
{
	return Mode.IsValid() && !Mode->IsAutomated() && Mode->ShotsDir.IsEmpty() && !Mode->bMenuBackdrop && !LGMandirWalk::Active();
}

float ULGMandir::NearestFoeM() const
{
	const ALGCharacter* A = Arin();
	float M = 1.0e9f;
	if (!A) return M;
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
		if (!It->IsDead() && !It->IsDummy()) M = FMath::Min(M, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), A->GetActorLocation()) / 100.0));
	return M;
}

LGM::FWorld ULGMandir::World() const
{
	LGM::FWorld W;
	const ALGCharacter* A = Arin();
	if (!A || !Mode.IsValid()) { W.bHeld = true; return W; }
	const FVector L = A->GetActorLocation();
	W.X = L.Y / 100.0;
	W.Z = -L.X / 100.0;
	W.bVeyrDead = Mode->GetChapter() == 1 && Mode->GetStage() == ELGStage::Altar;
	W.NearestFoeM = NearestFoeM();
	const UWorld* Wd = GetWorld();
	W.bHeld = MenuOpen() || A->IsMenuOpen() || (Wd && Wd->IsPaused()) || Mode->IsDefeatShowing();
	return W;
}

LGM::Sthan::FWorld ULGMandir::SthanWorld() const
{
	LGM::Sthan::FWorld W;
	const ALGCharacter* A = Arin();
	if (!A || !Mode.IsValid()) { W.bHeld = true; return W; }
	const FVector L = A->GetActorLocation();
	W.X = L.Y / 100.0;
	W.Z = -L.X / 100.0;
	W.Stage = Mode->GetChapter() == 1 && Mode->GetStage() != ELGStage::Directed ? static_cast<LGCore::Flow::EStage>(static_cast<int>(Mode->GetStage())) : LGCore::Flow::EStage::Complete;
	W.NearestFoeM = NearestFoeM();
	const UWorld* Wd = GetWorld();
	W.bHeld = MenuOpen() || A->IsMenuOpen() || (Wd && Wd->IsPaused()) || Mode->IsDefeatShowing() || A->IsCinematic() != Sthan.Holds();
	return W;
}

void ULGMandir::BeginAltar(const LGM::FSaved& Saved, bool bFromCheckpoint, bool bDoneBefore)
{
	if (!bMandir) return;
	bAltar = true;
	Scene.Restore(Saved);
	Yard.Restore(Scene.Stage);
	StageWas = Scene.Stage;
	LitWas = Scene.Lit;
	// a save from before the mandir that had gone past it: the scene stands done, written so the save is the mandir's own
	bStoodDone = bDoneBefore;
	if (bDoneBefore)
	{
		SaveScene();
		UE_LOG(LogLastGod, Log, TEXT("Mandir: a save from before the mandir, already past the shrine: the scene stands done"));
	}
	ALGCharacter* A = Arin();
	UE_LOG(LogLastGod, Log, TEXT("Mandir: the shrine after Veyr, %s, stage %s, %d of 7 lit%s"), bFromCheckpoint ? TEXT("from its checkpoint") : TEXT("played to"),
		UTF8_TO_TCHAR(LGM::StageName(Scene.Stage)), Scene.LitCount(), Scene.bRewards ? TEXT(", the rewards given") : TEXT(""));
	Coming.Begin(Scene.Stage);
	AskShiva(); // (Mahadev's court, now that Veyr has fallen)
	BareFoot.Load(A, bFromCheckpoint);
	if (!A || !Mode.IsValid() || !bFromCheckpoint) return;
	// a save restored with his blades on the floor places him at the threshold, facing the door; one with the diya in his
	// hand at the ember, where he took the fire (the checkpoint's own spot is the wind's line)
	if (Scene.BladesOnFloor())
	{
		Mode->PlaceArinJs(0.0, MP::ZOf(MP::BladesF - 0.6), 0.f, true);
		A->SetWeaponsLaid(true);
	}
	else if (Scene.CarriesFire()) Mode->PlaceArinJs(MP::StandAt.X, MP::StandAt.Z, 0.f, true);
}

void ULGMandir::StageChanged()
{
	if (!Mode.IsValid()) return;
	const bool bNowAltar = Mode->GetChapter() == 1 && Mode->GetStage() == ELGStage::Altar;
	if (bAltar && !bNowAltar)
	{
		// (the chapter's end, a defeat's respawn elsewhere, a QA jump: the scene's hold on him ends with it)
		bAltar = false;
		if (Mode->GetStage() == ELGStage::Complete) TellShivaEnd();
		StopLine();
		LineT = -1.f;
		StopPranam(0.f);
		if (ALGCharacter* A = Arin())
		{
			A->SetSheathed(false);
			A->SetWeaponsLaid(false);
			BareFoot.End(A);
		}
		ApplyArin(0.f);
		ApplyLens(LGM::ELens::Play);
		HideHud(false);
	}
}

// ---------------- one frame ----------------
void ULGMandir::Tick(float Dt)
{
	Dt = FMath::Clamp(Dt, 0.f, 0.1f);
	if (!Arin()) return;
	if (bMandir && bAltar)
	{
		const LGM::FWorld W = World();
		Scene.Step(Dt, W);
		LGM::FEvent E;
		while (Scene.Events.Pop(E)) OnEvent(E, false);
		if (Scene.Stage != StageWas || Scene.Lit != LitWas)
		{
			StageWas = Scene.Stage;
			LitWas = Scene.Lit;
			SaveScene();
		}
		if (Scene.Act == LGM::EAct::Voice && LineT >= 0.f) LineT += Dt;
		// his pranam's words run their own time; a laying that ends early (a foe: the blades stay on him) cuts the take
		if (PranamT >= 0.f) PranamT = PranamT + Dt < LGCore::Darshan::Line::SubtitleSeconds ? PranamT + Dt : -1.f;
		if (Scene.Act != LGM::EAct::Laying)
		{
			if (bPranamSaid && Scene.Stage != LGM::EStage::BladesLaid) StopPranam(0.15f);
			bPranamSaid = false;
		}
		const LGM::FOffer O = Scene.Offer(W);
		bOfferNow = O.Kind != LGM::EOffer::None && !(O.Kind == LGM::EOffer::Bell && Scene.DoorT >= 0.f) && !Scene.Holds();
	}
	else bOfferNow = false;
	if (bSthan) TickSthan(Dt);
	TickCourt(Dt);
	TickShiva(Dt);
	// E or USE already down as a bow comes into reach (pressed a step early): its hold begins there, as if pressed now. (The phone's
	// Simple USE is a tap away from a bow, so its layer presses it again for a thumb still on it: TouchMachine::UseTakesHold)
	const ALGCharacter* A = Arin();
	const EBow Now = A->IsCinematic() || A->IsMenuOpen() ? EBow::None : BowOffered();
	if (Now != EBow::None && Now != BowWas)
		for (const TCHAR* Key : { TEXT("IA_Pull"), TEXT("IA_Use"), TEXT("IA_Tether") })
			if (A->GetActionsHeld().Contains(Key)) { BowHoldTakes(true); break; }
	BowWas = Now;
	KeepFoesOff();
	if (bMandir)
	{
		ApplyLamps(Dt);
		ApplyDoors();
		ApplyBell(Dt);
	}
	ApplyCourt(Dt);
	ApplyArin(Dt);
	// (the sthan's bow; the mandir's scene; the cow eating, her own lens (after play-3: from behind him she was not in
	// the frame at all); else the play lens)
	const LGM::ELens SceneLens = bAltar ? Scene.Lens() : LGM::ELens::Play;
	ApplyLens(Sthan.Holds() ? Sthan.Lens() : SceneLens != LGM::ELens::Play ? SceneLens : SthanCourt.bFeeding ? LGM::ELens::Feed : LGM::ELens::Play);
	if (bMandir) ApplyFeet(Dt);
	HideHud((bAltar && Scene.Holds()) || Sthan.Holds() || (bShiva && Shiva.Bare()));
	ApplySnow(bAltar);
	if (bMandir) ApplyDusk(Dt);
	ApplyWords();
	if (RewardToast >= 0.f && (RewardToast += Dt) > 0.6f)
	{
		RewardToast = -1.f;
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The fire will raise you once, in the chapter ahead"), ULGProgressSubsystem::Ember, 3.4f);
	}
}

void ULGMandir::TickSthan(float Dt)
{
	// the bow is offered once the court's bell has rung in this visit (LGCore/LGCourt.h)
	const LGM::Sthan::FWorld W = SthanCourt.ForBow(SthanWorld());
	Sthan.Step(Dt, W);
	LGM::FEvent E;
	while (Sthan.Events.Pop(E)) OnEvent(E, true);
	if (!bOfferNow && (Sthan.Offered(W) || Sthan.bHolding)) bOfferNow = true;
}

bool ULGMandir::Tap()
{
	if (!bMandir || !bAltar) return false;
	ALGCharacter* A = Arin();
	if (!A || A->IsCinematic()) return false;
	const LGM::FWorld W = World();
	const LGM::FOffer O = Scene.Offer(W);
	if (O.Kind == LGM::EOffer::None || O.Kind == LGM::EOffer::Bow) return false;
	if (!Scene.Tap(W)) return false;
	// he turns to what he answers and reaches for it (the lamp's bowl, the bell's ring, the ember); the blades are laid
	// facing the door
	FVector To = FVector::ZeroVector;
	switch (O.Kind)
	{
	case LGM::EOffer::Fire: To = Ue(LGM::PromptAnchor(LGM::EOffer::Fire)); break;
	case LGM::EOffer::Lamp: To = Ue(LGM::FlameAt(O.Index)); break;
	case LGM::EOffer::Bell: To = Ue(LGM::PromptAnchor(LGM::EOffer::Bell)); break;
	default: break;
	}
	if (UCharacterMovementComponent* Move = A->GetCharacterMovement()) Move->StopMovementImmediately();
	// (the blades are laid from anywhere on the porch the bell is rung from, up to 2.2 m from the threshold's spot.  he stands on it from the laying's first frame, in its cut, ApplyArin; until then he slid there over the floor)
	if (O.Kind == LGM::EOffer::Blades) bLayPlace = true;
	else
	{
		const FVector D = (To - A->GetActorLocation()) * FVector(1, 1, 0);
		if (D.SizeSquared() > 100.0) A->SetActorRotation(FRotator(0.f, D.Rotation().Yaw, 0.f));
		if (ULGComboComponent* Combo = A->GetCombo()) Combo->Interrupt();
		LGAnim::Play(A, TEXT("interact"), MP::ReachSeconds + 0.3f);
	}
	UE_LOG(LogLastGod, Log, TEXT("Mandir: tap, %s %d"), O.Kind == LGM::EOffer::Fire ? TEXT("the fire") : O.Kind == LGM::EOffer::Lamp ? TEXT("lamp") : O.Kind == LGM::EOffer::Bell ? TEXT("the bell") : TEXT("the blades"), O.Index);
	return true;
}

ULGMandir::EBow ULGMandir::BowOffered() const
{
	if (!Arin()) return EBow::None;
	// (the bow only where it is the nearer offer: by the bell or the cow the press is a tap, LGCourtRuntime.cpp)
	if (bSthan && SthanCourt.Offer(SthanWorld(), Sthan) == LGCore::Mandir::Court::ESthanOffer::Bow) return EBow::Sthan;
	if (bMandir && bAltar && Scene.BowOffered(World())) return EBow::Hall;
	// Mahadev's open court: the bow at the flags before the steps
	return bShiva && Shiva.Offered(ShivaWorld()) ? EBow::Court : EBow::None;
}

bool ULGMandir::BowHoldTakes(bool bPressed)
{
	if (!Arin()) return false;
	if (bPressed)
		switch (BowOffered())
		{
		case EBow::Sthan: Sthan.Hold(true); return true;
		case EBow::Hall: Scene.Hold(true); return true;
		case EBow::Court: Shiva.Hold(true); return true;
		case EBow::None: return false;
		}
	if (bSthan && Sthan.bHolding) { Sthan.Hold(false); return true; }
	if (bMandir && bAltar && Scene.bHolding) { Scene.Hold(false); return true; }
	if (bShiva && Shiva.bHolding) { Shiva.Hold(false); return true; }
	return false;
}

bool ULGMandir::Holds() const
{
	return (bMandir && bAltar && Scene.Holds()) || Sthan.Holds() || (bShiva && Shiva.Holds());
}

void ULGMandir::Hold(bool bDown)
{
	if (Sthan.Holds()) Sthan.Hold(bDown);
	else if (bShiva && Shiva.Holds()) Shiva.Hold(bDown);
	else if (bAltar) Scene.Hold(bDown);
}

bool ULGMandir::OwnsPrompt() const
{
	if (bShiva && !Shiva.bDone && Scene.Stage == LGM::EStage::BladesTaken)
	{
		const LGCore::Shiva::FWorld SW = ShivaWorld();
		if (LGCore::Shiva::InCourt(SW.X, SW.Z) || LGCore::Shiva::OnTheWay(SW.X, SW.Z)) return true;
	}
	// (nor the ember's while the east gate still waits for the court, ALGGameMode::Interact)
	return bMandir && bAltar && (Scene.Stage != LGM::EStage::BladesTaken || !Coming.WayReady());
}

bool ULGMandir::Objective(FText& Out) const
{
	if (!bMandir || !bAltar) return false;
	switch (Scene.Stage)
	{
	case LGM::EStage::Idle:
		Out = Scene.Lit == 0 ? NSLOCTEXT("LastGod", "MandirFire", "Take the fire from the ember · E") : NSLOCTEXT("LastGod", "MandirFireAgain", "The wind took the flame. Take the fire again · E");
		if (Scene.BellMarked()) Out = NSLOCTEXT("LastGod", "MandirBell", "Ring the bell · E");
		return true;
	case LGM::EStage::Carrying:
		Out = Scene.BellMarked() ? NSLOCTEXT("LastGod", "MandirBell", "Ring the bell · E")
			: FText::Format(NSLOCTEXT("LastGod", "MandirLamps", "Light the seven lamps · {0} of 7"), FText::AsNumber(Scene.LitCount()));
		return true;
	case LGM::EStage::BellRung:
		Out = Scene.DoorsFullyOpen() ? NSLOCTEXT("LastGod", "MandirLay", "Lay your blades at the threshold · E") : NSLOCTEXT("LastGod", "MandirDoors", "The doors open");
		return true;
	case LGM::EStage::BladesLaid:
		Out = NSLOCTEXT("LastGod", "MandirBow", "Bow on the stone · hold E");
		return true;
	case LGM::EStage::Complete:
		Out = NSLOCTEXT("LastGod", "MandirTake", "Take up your blades");
		return true;
	case LGM::EStage::BladesTaken:
		// (Mahadev's open court: the way on runs through it)
		// (while the gate still waits for the court too: the ember's line would send him down to the chapter's end)
		if ((bShiva || !Coming.WayReady()) && !Shiva.bDone)
		{
			const LGCore::Shiva::FWorld SW = ShivaWorld();
			if (const char* O = LGCore::Shiva::Objective(Shiva, SW.X, SW.Z)) { Out = FText::FromString(UTF8_TO_TCHAR(O)); return true; }
			return false;
		}
		Out = NSLOCTEXT("LastGod", "MandirEast", "Touch the ember. The road east · E");
		return true;
	default:
		return false;
	}
}

bool ULGMandir::ObjectiveTarget(FVector& Out) const
{
	const ALGCharacter* A = Arin();
	if (!A || !bMandir || !bAltar || Scene.Holds()) return false;
	const double Z = A->GetActorLocation().Z;
	switch (Scene.Stage)
	{
	case LGM::EStage::Idle:
		if (Scene.BellMarked()) Out = LG::FromJs(MP::BellAt.X, 0.0, MP::BellAt.Z);
		else Out = LG::FromJs(MP::EmberAt.X, 0.0, MP::EmberAt.Z);
		break;
	case LGM::EStage::Carrying:
	{
		if (Scene.BellMarked()) { Out = LG::FromJs(MP::BellAt.X, 0.0, MP::BellAt.Z); break; }
		// the nearest dark lamp
		const FVector L = A->GetActorLocation();
		double Best = 1e18;
		for (int I = 0; I < LGM::NumLamps; ++I)
		{
			if (Scene.LampLit(I)) continue;
			const FVector P = LG::FromJs(MP::LampAt[I].X, 0.0, MP::LampAt[I].Z);
			const double D = FVector::Dist2D(P, L);
			if (D < Best) { Best = D; Out = P; }
		}
		if (Best > 1e17) return false;
		break;
	}
	// (from the bell on the doors stand open onto the murti: no marker is drawn past the porch)
	case LGM::EStage::BladesTaken:
		if ((bShiva || !Coming.WayReady()) && !Shiva.bDone)
		{
			// the lane from the east walk, then its top, then the court's gate. From the forecourt on no mark at all: the lamps lead
			// him, and the goal's line says what for (LGCore::Shiva::Objective)
			namespace SP = LGCore::Shiva::Plan;
			const LGCore::Shiva::FWorld SW = ShivaWorld();
			if (Shiva.Bare() || Shiva.Strolls(SW)) return false;
			Out = SP::FOf(SW.Z) < SP::ForecourtF0 - 0.5 ? LG::FromJs((SP::LaneX0 + SP::LaneX1) / 2.0, 0.0, SP::ZOf(SP::ForecourtF0 + 1.0)) : LG::FromJs(SP::AxisX, 0.0, SP::ZOf(SP::CourtF0 + 1.0));
			break;
		}
		Out = LG::FromJs(MP::EmberAt.X, 0.0, MP::EmberAt.Z);
		break;
	default:
		return false;
	}
	Out.Z = Z;
	return true;
}

bool ULGMandir::Mark(FVector& At, float& OutFill, bool& bHold) const
{
	const ALGCharacter* A = Arin();
	if (!A || A->IsMenuOpen()) return false;
	OutFill = 0.f;
	bHold = false;
	if (bSthan && !Sthan.Holds())
	{
		const LGM::Sthan::FWorld SW = SthanWorld();
		// the court's bell (its pull ring) and the cow (over her head): taps, no fill
		const LGCore::Mandir::Court::ESthanOffer CO = SthanCourt.Offer(SW, Sthan);
		if (CO == LGCore::Mandir::Court::ESthanOffer::Bell || CO == LGCore::Mandir::Court::ESthanOffer::Cow)
		{
			At = Ue(CO == LGCore::Mandir::Court::ESthanOffer::Bell ? LGCore::Mandir::Court::SthanBellAnchor(SthanGroundY) : LGCore::Mandir::Court::CowAnchor(SthanGroundY));
			return true;
		}
		if (Sthan.Offered(SthanCourt.ForBow(SW)) || Sthan.bHolding)
		{
			At = Ue(LGM::Sthan::PromptAnchor(SthanGroundY)) + FVector(0, 0, 40.0);
			OutFill = Sthan.BowFill();
			bHold = true;
			return true;
		}
	}
	// Mahadev's open court: the hold's ring on the flags (never on the figure)
	if (bShiva && !Shiva.Holds() && (Shiva.Offered(ShivaWorld()) || Shiva.bHolding))
	{
		namespace SP = LGCore::Shiva::Plan;
		At = LG::FromJs(SP::BowAt.X, SP::FloorY, SP::BowAt.Z) + FVector(0, 0, 25.0);
		OutFill = Shiva.BowFill();
		bHold = true;
		return true;
	}
	if (!bMandir || !bAltar || Scene.Holds() || A->IsCinematic()) return false;
	const LGM::FOffer O = Scene.Offer(World());
	switch (O.Kind)
	{
	case LGM::EOffer::None: return false;
	// (the bell's mark only before its first strike: from then the doors stand open onto the murti behind it)
	case LGM::EOffer::Bell: if (Scene.DoorT >= 0.f) return false; break;
	default: break;
	}
	At = Ue(LGM::PromptAnchor(O.Kind, O.Index));
	// (the floor marks a little over the floor, the ember's over its fire)
	if (O.Kind == LGM::EOffer::Blades || O.Kind == LGM::EOffer::Bow) At.Z += 25.0;
	if (O.Kind == LGM::EOffer::Fire) At.Z += 90.0;
	if (O.Kind == LGM::EOffer::Bow) { OutFill = Scene.BowFill(); bHold = true; }
	return true;
}

// ---------------- what the events do ----------------
void ULGMandir::OnEvent(const LGM::FEvent& E, bool bIsSthan)
{
	ALGCharacter* A = Arin();
	const char* Key = LGM::EventName(E.Kind);
	UE_LOG(LogLastGod, Log, TEXT("Mandir: %s%s"), UTF8_TO_TCHAR(Key), E.Index >= 0 ? *FString::Printf(TEXT(" %d"), E.Index) : TEXT(""));
	LGEventsRuntime::StageReached(1, UTF8_TO_TCHAR(Key));
	ULGMusicSubsystem* M = ULGMusicSubsystem::Get(Mode.Get());
	switch (E.Kind)
	{
	case LGM::EEvent::FireTaken:
		LGAudio::Play(Mode.Get(), Ue(LGM::PromptAnchor(LGM::EOffer::Fire)), { TEXT("mandir_catch") }, 0.7f, 0.f);
		break;
	case LGM::EEvent::LampCaught:
		NewestLamp = E.Index;
		NewestT = 0.f;
		LGAudio::Play(Mode.Get(), Ue(LGM::FlameAt(E.Index)), { TEXT("mandir_catch") }, 0.9f, 0.f);
		break;
	case LGM::EEvent::BellRung:
		BellT = 0.f;
		Yard.OnBell();
		if (Bell.IsValid()) LGAudio::Play(Mode.Get(), Bell->GetActorLocation(), { TEXT("mandir_bell") }, 1.f, 0.f);
		break;
	case LGM::EEvent::DoorsStarted:
		LGAudio::Play(Mode.Get(), LG::FromJs(0.0, MP::HallFloorY + 1.8, MP::ZOf(MP::DoorF)), { TEXT("mandir_door") }, 0.9f, 0.f);
		break;
	case LGM::EEvent::BowBegun:
		if (A) A->SetActorRotation(FRotator(0.f, 0.f, 0.f));
		if (M) M->Silence(1.5f, TEXT("the mandir's bow"));
		break;
	case LGM::EEvent::VoiceBegun:
		SayLine();
		break;
	case LGM::EEvent::Skipped:
		StopLine();
		break;
	case LGM::EEvent::RewardsGranted:
		StopLine();
		LineT = -1.f;
		Grant();
		if (M) M->Explore(TEXT("mountain"), TEXT("the mandir answered"));
		break;
	case LGM::EEvent::BladesTaken:
		if (bToastDue) { bToastDue = false; RewardToast = 0.f; }
		break;
	case LGM::EEvent::SthanBowBegun:
		// facing the murti across the steps (+x)
		if (A) A->SetActorRotation(FRotator(0.f, 90.f, 0.f));
		if (M) M->Silence(1.2f, TEXT("the sthan's bow"));
		break;
	case LGM::EEvent::SthanBowDone:
		if (M) M->Explore(NAME_None, TEXT("the sthan's bow done"));
		break;
	case LGM::EEvent::SthanRewardsGranted:
		if (A && A->GetHealth()) A->GetHealth()->ResetHealth();
		if (ULGSaveSubsystem* Saves = Mode->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>()) Saves->SaveSthan(true, WriteAllowed());
		// a checkpoint before the mountain gate (the gate's own: "ascent" is not a checkpoint a save opens), only while the
		// gate is shut: in the ascent it would have him burn the seal again (LGCore::Mandir::Sthan::GivesCheckpoint)
		if (LGM::Sthan::GivesCheckpoint(SthanWorld().Stage)) Mode->SaveChapterOne(ELGStage::Gate);
		break;
	default:
		break;
	}
	(void)bIsSthan;
}

void ULGMandir::Grant()
{
	ALGCharacter* A = Arin();
	// full health, the second life for the chapter ahead, a checkpoint here with the scene as it stands (the road east:
	// the ember's E ends the chapter once his blades are his again)
	if (A && A->GetHealth()) A->GetHealth()->ResetHealth();
	if (ULGSaveSubsystem* Saves = Mode->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
	{
		Saves->GiveSecondLives(LGM::MandirRewards.SecondLives, false);
		const LGM::FSaved S = Scene.Save();
		Saves->SaveMandir(S.Stage, S.Lamps, S.bRewards, false);
	}
	StageWas = Scene.Stage;
	LitWas = Scene.Lit;
	Mode->SaveChapterOne(ELGStage::Altar);
	bToastDue = true;
}

void ULGMandir::SaveScene()
{
	if (!Mode.IsValid()) return;
	if (ULGSaveSubsystem* Saves = Mode->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
	{
		const LGM::FSaved S = Scene.Save();
		Saves->SaveMandir(S.Stage, S.Lamps, S.bRewards, WriteAllowed());
	}
}

void ULGMandir::SayLine()
{
	LineT = 0.f;
	if (!LineSound) return;
	const float Volume = LGAudio::VoiceVolume();
	if (Volume > 0.001f)
		if (UAudioComponent* V = UGameplayStatics::SpawnSound2D(Mode.Get(), LineSound, Volume))
		{
			LineVoice = V;
			ULGMusicSubsystem::Voice(Mode.Get(), LineSound);
		}
	UE_LOG(LogLastGod, Log, TEXT("Mandir: the voice line, Vishnu's (%s, %.2f s, voice %s at %.2f)"), *LineSound->GetName(), LineSound->GetDuration(), LineVoice.IsValid() ? TEXT("on") : TEXT("off"), Volume);
}

void ULGMandir::StopLine()
{
	UAudioComponent* V = LineVoice.Get();
	LineVoice.Reset();
	if (V && V->IsPlaying())
	{
		V->FadeOut(0.25f, 0.f);
		ULGMusicSubsystem::VoiceCut(Mode.Get(), 0.25f);
	}
}

void ULGMandir::SayPranam()
{
	bPranamSaid = true;
	PranamT = 0.f;
	PranamVoice.Reset();
	const float Volume = LGAudio::VoiceVolume();
	if (PranamSound && LGCore::Darshan::Line::Voiced(Volume))
		if (UAudioComponent* V = UGameplayStatics::SpawnSound2D(Mode.Get(), PranamSound, Volume))
		{
			PranamVoice = V;
			ULGMusicSubsystem::Voice(Mode.Get(), PranamSound);
		}
	UE_LOG(LogLastGod, Log, TEXT("Mandir: Pranam, Prabhu on the kneel (voice %s at %.2f)"), PranamVoice.IsValid() ? TEXT("on") : PranamSound ? TEXT("off") : TEXT("missing"), Volume);
}

void ULGMandir::StopPranam(float FadeSeconds)
{
	PranamT = -1.f;
	UAudioComponent* V = PranamVoice.Get();
	PranamVoice.Reset();
	if (V && V->IsPlaying())
	{
		if (FadeSeconds > 0.f) V->FadeOut(FadeSeconds, 0.f);
		else V->Stop();
		ULGMusicSubsystem::VoiceCut(Mode.Get(), FadeSeconds);
	}
}

// ---------------- the pieces ----------------
void ULGMandir::ApplyLamps(float Dt)
{
	UWorld* W = GetWorld();
	UMaterialParameterCollectionInstance* Mpc = W && Collection ? W->GetParameterCollectionInstance(Collection) : nullptr;
	Clock += Dt;
	for (int32 I = 0; I < LGM::NumLamps; ++I)
	{
		const float Level = Scene.LampLevel(I);
		// a flame's flicker: two slow waves and a quick one, its own phase (what its light and its reach on the stone take)
		const float Flick = Level > 0.f ? 0.86f + 0.08f * FMath::Sin(Clock * 7.3f + I * 1.9f) + 0.04f * FMath::Sin(Clock * 13.1f + I * 0.7f) + 0.02f * FMath::Sin(Clock * 23.0f + I * 2.3f) : 0.f;
		if (Mpc) Mpc->SetScalarParameterValue(FName(*FString::Printf(TEXT("Lamp%d"), I)), Level * Flick);
		if (UPointLightComponent* L = LightOf(FlameLights.IsValidIndex(I) ? FlameLights[I].Get() : nullptr); L && FlameLightFull.IsValidIndex(I))
			L->SetIntensity(FlameLightFull[I] * Level * Flick);
		AActor* F = Flames.IsValidIndex(I) ? Flames[I].Get() : nullptr;
		if (!F) continue;
		Show(F, Level > 0.f);
		if (Level > 0.f && FlameScale.IsValidIndex(I)) F->SetActorScale3D(FlameScale[I] * FMath::Lerp(0.3f, 1.f, Level));
	}
	// the row of diyas along the path catches with its pillar, once the pillar's flame has risen half way
	for (const TPair<int32, TWeakObjectPtr<AActor>>& R : RowFlames)
		Show(R.Value.Get(), Scene.LampLevel(R.Key) >= 0.5f);
	// A: at the newest flame, a burst as it catches settling to a glow; B: low in the hall, with the doors
	NewestT += Dt;
	// (in the hall A is up at the murti's face, LGM::FaceLit. Out of one place before it is up at the other; lens V cuts to the
	// seventh flame, so there it is home at once)
	const float FaceCandelas = CVarDarshanLight.GetValueOnGameThread();
	const ALGCharacter* Him = Arin();
	const bool bCut = Scene.Lens() == LGM::ELens::V, bFace = FaceCandelas > 0.f && Him && LGM::FaceLit(MP::FOf(-Him->GetActorLocation().X / 100.0), Scene.DoorsOpen(), Scene.Lens());
	const float FaceWas = FaceW;
	if (bCut) { FaceW = 0.f; FlameW = 1.f; }
	else if (FlameW > 0.f && bFace) FlameW = FMath::FInterpConstantTo(FlameW, 0.f, Dt, 4.f);
	else FaceW = FMath::FInterpConstantTo(FaceW, bFace ? 1.f : 0.f, Dt, 1.f / MP::FaceLightSeconds);
	if (!bFace && FaceW <= 0.f) FlameW = FMath::FInterpConstantTo(FlameW, 1.f, Dt, 1.f / MP::FaceLightSeconds);
	if (UPointLightComponent* L = LightOf(LightA.Get()))
	{
		const int32 I = NewestLamp >= 0 ? NewestLamp : (Scene.LampLit(LGM::Lamp::C7) ? LGM::Lamp::C7 : -1);
		const float Reach = FaceW > 0.f ? MP::FaceLightReachM * 100.f : LightAReachCm;
		if (!FMath::IsNearlyEqual(L->AttenuationRadius, Reach, 1.f)) L->SetAttenuationRadius(Reach);
		// (wide only up there: at the flames it is one flame's again)
		const float Wide = FaceW > 0.f ? CVarDarshanWide.GetValueOnGameThread() : 0.f;
		if (!FMath::IsNearlyEqual(L->SoftSourceRadius, Wide, 0.5f)) L->SetSoftSourceRadius(Wide);
		if (FaceW > 0.f)
		{
			L->SetWorldLocation(Ue(MP::FaceLightAt));
			L->SetIntensity(FaceCandelas * Ease(FaceW) * (0.94f + 0.04f * FMath::Sin(Clock * 6.1f) + 0.02f * FMath::Sin(Clock * 14.3f)));
			if (FaceWas <= 0.f) UE_LOG(LogLastGod, Log, TEXT("Mandir: a lamp's light on the murti's face, %.0f candelas"), FaceCandelas);
		}
		else if (I < 0) L->SetIntensity(0.f);
		else
		{
			L->SetWorldLocation(Ue(LGM::FlameAt(I)) + FVector(0, 0, 20.0));
			L->SetIntensity((LightARest + (LightAPeak - LightARest) * FMath::Exp(-NewestT / 0.6f)) * FlameW);
		}
	}
	if (UPointLightComponent* L = LightOf(LightB.Get())) L->SetIntensity(LightBOpen * Ease(Scene.DoorsOpen()));
}

namespace LGShivaRt { bool MorningStands(); }

void ULGMandir::ApplyDusk(float Dt)
{
	// the courtyard at dusk: inside the mandir's ground (the ember's stand to the hall's back wall) the play camera and the
	// scene's lens take a warmer, darker grade (exposure down 1.3 stops, the white point warm, cool shadows, more bloom), so
	// the flames carry the place. Eased in over 1.5 s; the look's own values everywhere else. The grade is on the camera's
	// own post-process, the fields the death grade does not touch
	ALGCharacter* A = Arin();
	if (!A) return;
	if (!bDuskBase)
	{
		bDuskBase = true;
		for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
			if (It->bUnbound) { DuskBase = It->Settings; break; }
	}
	const FVector L = A->GetActorLocation();
	const double X = L.Y / 100.0, F = MP::FOf(-L.X / 100.0);
	// (from the altar stage on, and after the scene is done: never in the fight before it, at the ember's line)
	// (Mahadev's court lies inside these lines: after the bow, as his own lens came back to him in the lit court, the morning fell to this dusk in
	// one frame and stayed in it until the gate's lens. From the bow on the dusk is off, gone long before his lens is his again; back, eased, with the chapter's sky)
	const bool bIn = !LGShivaRt::MorningStands() && (bAltar || Scene.bRewards) && (Scene.Lens() != LGM::ELens::Play || (F > MP::DuskFromF && FMath::Abs(X) < MP::Court.X1));
	const float Was = DuskW;
	DuskW = FMath::FInterpConstantTo(DuskW, bIn ? 1.f : 0.f, Dt, 1.f / 1.5f);
	if (DuskW == Was && DuskW == 0.f) return;
	GradeDusk(A->FindComponentByClass<UCameraComponent>(), DuskW);
	if (Lens) GradeDusk(Lens->GetCameraComponent(), DuskW);
	if (DuskW != Was) TintDuskSky(DuskW);
}

void ULGMandir::TintDuskSky(float W)
{
	// (the coordinator, on the pass 2 stills: the sky beyond the doors and over the courtyard still read as an
	// overcast noon): the look's height fog and its sky atmosphere take a dusk colour with the grade, warm rose low and
	// dimmer, and go back to the look's own as he leaves. Two colours on components the map already draws: no cost on a
	// phone. The look's values are read each time the tint starts from nothing, so a look applied meanwhile is kept
	if (!DuskFog.IsValid() || !DuskSky.IsValid())
	{
		for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It && !DuskFog.IsValid(); ++It) DuskFog = It->GetComponent();
		for (TActorIterator<ASkyAtmosphere> It(GetWorld()); It && !DuskSky.IsValid(); ++It) DuskSky = It->GetComponent();
	}
	UExponentialHeightFogComponent* Fog = DuskFog.Get();
	USkyAtmosphereComponent* Sky = DuskSky.Get();
	if (W > 0.f && !bDuskSkyBase)
	{
		bDuskSkyBase = true;
		if (Fog) DuskFogBase = Fog->FogInscatteringLuminance;
		if (Sky) DuskSkyBase = Sky->SkyLuminanceFactor;
	}
	if (!bDuskSkyBase) return;
	if (Fog) Fog->SetFogInscatteringColor(FMath::Lerp(DuskFogBase, DuskFogBase * FLinearColor(0.80f, 0.50f, 0.42f, 1.f), W));
	if (Sky) Sky->SetSkyLuminanceFactor(FMath::Lerp(DuskSkyBase, DuskSkyBase * FLinearColor(0.78f, 0.50f, 0.40f, 1.f), W));
	if (W <= 0.f) bDuskSkyBase = false;
}

void ULGMandir::GradeDusk(UCameraComponent* C, float W) const
{
	if (!C) return;
	FPostProcessSettings& P = C->PostProcessSettings;
	const FPostProcessSettings& B = DuskBase;
	const bool bOn = W > 0.f;
	const float BiasBase = B.bOverride_AutoExposureBias ? B.AutoExposureBias : 0.f;
	const float TempBase = B.bOverride_WhiteTemp ? B.WhiteTemp : 6500.f;
	const FVector4 GainBase = B.bOverride_ColorGain ? B.ColorGain : FVector4(1, 1, 1, 1);
	const FVector4 ShadowBase = B.bOverride_ColorGainShadows ? B.ColorGainShadows : FVector4(1, 1, 1, 1);
	const float BloomBase = B.bOverride_BloomIntensity ? B.BloomIntensity : 0.675f;
	P.bOverride_AutoExposureBias = P.bOverride_WhiteTemp = P.bOverride_ColorGain = P.bOverride_ColorGainShadows = P.bOverride_BloomIntensity = bOn;
	P.AutoExposureBias = FMath::Lerp(BiasBase, BiasBase - 1.3f, W);
	P.WhiteTemp = FMath::Lerp(TempBase, 8200.f, W);
	P.ColorGain = FMath::Lerp(GainBase, FVector4(GainBase.X * 1.06f, GainBase.Y * 0.93f, GainBase.Z * 0.80f, GainBase.W), W);
	P.ColorGainShadows = FMath::Lerp(ShadowBase, FVector4(0.80f, 0.84f, 1.0f, 1.f), W);
	P.BloomIntensity = FMath::Lerp(BloomBase, 1.0f, W);
}

void ULGMandir::ApplySnow(bool bAtAltar)
{
	// the falling snow rides his play camera (ALGCharacter::BeginPlay): in the porch, the hall and the scene's lenses it
	// fell indoors, and in lens A1 a flake passed the murti as a white blur. Hidden there, back outside
	ALGCharacter* A = Arin();
	if (!A) return;
	if (!SnowFall.IsValid())
	{
		TInlineComponentArray<UNiagaraComponent*> Systems(A);
		for (UNiagaraComponent* C : Systems)
			if (C && C->GetAsset() && C->GetAsset()->GetName() == TEXT("NS_SnowFall")) { SnowFall = C; break; }
		if (!SnowFall.IsValid()) return;
	}
	const FVector L = A->GetActorLocation();
	const double X = L.Y / 100.0, F = MP::FOf(-L.X / 100.0);
	const bool bIndoors = bAtAltar && (Scene.Lens() != LGM::ELens::Play || (F >= MP::PorchFrontF - 0.5 && FMath::Abs(X) <= 4.7));
	if (SnowFall->bHiddenInGame != bIndoors) SnowFall->SetHiddenInGame(bIndoors);
}

void ULGMandir::ApplyDoors()
{
	// inward and fully back against the wall (the spec's door row); 175 rather than 180 so a leaf never sinks into the
	// wall's inner face. (opened them 90 degrees: the right leaf stood in lens A1 and both framed V)
	constexpr float Swing = 175.f;
	const float E = Ease(Scene.DoorsOpen());
	if (AActor* D = DoorL.Get()) D->SetActorRotation(DoorLRot0 + FRotator(0.f, -Swing * E, 0.f));
	if (AActor* D = DoorR.Get()) D->SetActorRotation(DoorRRot0 + FRotator(0.f, Swing * E, 0.f));
	if (AActor* B = DoorBlock.Get())
	{
		const bool bBlock = !Scene.DoorsFullyOpen();
		if (B->GetActorEnableCollision() != bBlock) B->SetActorEnableCollision(bBlock);
	}
}

void ULGMandir::ApplyBell(float Dt)
{
	BellT += Dt;
	AActor* B = Bell.Get();
	if (!B) return;
	// 12 degrees each way, at rest in about 4 s
	const float Angle = BellT < 6.f ? 12.f * FMath::Exp(-BellT / 1.3f) * FMath::Sin(BellT * 2.f * UE_PI / 1.6f) : 0.f;
	B->SetActorRotation(BellRot0 + FRotator(Angle, 0.f, 0.f));
}

void ULGMandir::ApplyArin(float Dt)
{
	ALGCharacter* A = Arin();
	if (!A) return;
	const bool bScene = bMandir && bAltar, bLaying = bScene && Scene.Act == LGM::EAct::Laying;
	if (bLaying && bLayPlace) PlaceForLaying(A);
	bLayPlace = false;
	// his blades: sheathed while he carries the fire or inside the mandir's acts, on the threshold from the laying until he
	// takes them back
	// (Mahadev's open court: sheathed inside it, laid on the flags through the kneel and the rise to his face)
	const bool bShivaHere = bShiva && Scene.Stage == LGM::EStage::BladesTaken;
	// (on the way out they lie there until the black that puts his boots on too: ApplyFeet)
	const bool bStill = bScene && Scene.Stage == LGM::EStage::BladesTaken && BareFoot.AtDoor();
	A->SetSheathed((bScene && !Scene.WeaponsAllowed(World())) || bStill || (bShivaHere && Shiva.Sheathed(ShivaWorld())));
	if (bScene) A->SetWeaponsLaid(Scene.LaidDown() || bStill || (bShivaHere && Shiva.BladesDown()));
	if (bScene && A->AreWeaponsLaid()) LayAside(A, bShivaHere && !bStill);
	LayBlades(A, bLaying);
	// (lg.HolyHands): at the sthan from the first thing he does there (LGCore/LGCourt.h), never under a blow or a guard
	const bool bUses = A->IsGuarding() || A->IsHammerOut() || (A->GetCombo() && A->GetCombo()->GetCurrentMove());
	A->SetHolyHands(bSthan && !bUses && ALGCharacter::HolyHandsOn() && LGM::Court::FSthanCourt::HandsFree(SthanWorld(), SthanCourt.bReaching || SthanCourt.bFeeding || Sthan.Holds(), A->bHolyHands));
	// the diya: in his left hand while he carries the fire, set down by the blades from the laying's cut on
	const bool bDown = bScene && (Scene.DiyaSetDown() || (bLaying && Scene.CarriesFire()));
	const bool bHand = bScene && Scene.CarriesFire() && !bDown;
	Show(DiyaDown.Get(), bDown);
	Show(DiyaDownFlame.Get(), bDown);
	Show(DiyaHand.Get(), bHand);
	Show(DiyaHandFlame.Get(), bHand);
	if (bHand && A->GetMesh())
	{
		static const FName Hand(TEXT("hand_l"));
		const FVector At = (A->GetMesh()->DoesSocketExist(Hand) ? A->GetMesh()->GetSocketLocation(Hand) : A->GetActorLocation() + A->GetActorRightVector() * -25.0) + FVector(0, 0, 4.0);
		const FRotator R(0.f, A->GetActorRotation().Yaw, 0.f);
		if (AActor* D = DiyaHand.Get()) D->SetActorLocationAndRotation(At, R);
		if (AActor* F = DiyaHandFlame.Get()) F->SetActorLocationAndRotation(At + FVector(0, 0, 4.0), R);
	}
	// held in a scene: the laying, the settle, the voice line; the sthan's settle
	const bool bHolds = Holds();
	if (bHolds != bHeldCine)
	{
		bHeldCine = bHolds;
		A->SetCinematic(bHolds);
		if (!bHolds) A->SetLookHeld(false);
	}
	// he kneels (at the threshold the blades go down with him, LayBlades); held still once down, as the awakening holds it
	const bool bKneels = (bScene && Scene.Kneels()) || Sthan.Kneels() || (bShiva && Shiva.Kneels());
	const float KneelLeft = bShiva ? Shiva.KneelLeft() : -1.f;
	A->SetWalkOnly(bShiva && !bChapterOn && Shiva.Strolls(ShivaWorld()));
	if (bKneels && !bKneeling)
	{
		bKneeling = true;
		KneelT = 0.f;
		KneelLength = LGCore::Darshan::LaySeconds - LGCore::Darshan::KneelAt + LGCore::Darshan::FadeOutSeconds + 2.f;
		// Mahadev's court: a slow kneel, down (held) at KneelDownSeconds (round 5)
		if (bShiva && Shiva.Kneels() && !(bScene && Scene.Kneels()) && !Sthan.Kneels()) KneelLength = LGCore::Shiva::Plan::KneelDownSeconds / 0.9f;
		LGAnim::Play(A, ALGGameMode::AwakeningKneel(), KneelLength, 0.f, ALGCharacter::HolyHandsOn() ? MP::KneelEaseSeconds : -1.f);
		// on the threshold's kneel, laying the blades down: "Pranam, Prabhu", as the darshan has him say it (the take's
		// own 50 ms lead-in puts the first word where the kneel's blend reaches the pose), once in a laying
		if (bScene && Scene.Act == LGM::EAct::Laying && !bPranamSaid) SayPranam();
	}
	else if (!bKneels && bKneeling && KneelLeft > 0.f) LGAnim::Pose(A, ALGGameMode::AwakeningKneel(), 0.9f * KneelLeft);   // Mahadev's court: he stands as he knelt
	else if (!bKneels && bKneeling)
	{
		bKneeling = false;
		// (up as slowly as he went down, where the scene still holds him; where he may walk at once, 0.35 s as before:
		// longer, he would slide off on his knees. The court's scene skipped: on his feet at the cut, not seen springing up)
		LGAnim::Stop(A, ALGGameMode::AwakeningKneel(), bShiva && Shiva.Act == LGCore::Shiva::EAct::Stay ? 0.f
			: bHeldCine && ALGCharacter::HolyHandsOn() ? MP::KneelEaseSeconds : 0.35f);
	}
	if (bKneeling && KneelT >= 0.f)
	{
		KneelT += Dt;
		if (KneelT >= KneelLength * 0.9f) { LGAnim::Freeze(A, ALGGameMode::AwakeningKneel()); KneelT = -1.f; }
	}
	// he is held to the scene's lines (the door's until the blades are laid, the stop line in the hall; inside the gate
	// while they lie on the threshold). Before it (Veyr's fight and all before) he stays this side of the ember's line, as
	// every foe does (KeepFoesOff): no fight is taken onto the mandir's ground. Before it only: once the chapter goes on
	// (Complete, walked out past the courtyard's exit line) the line lets him be (LGCore::Mandir::HeldBeforeTheScene;,
	// play-3: put back on it from 17.5 m beyond, into the east cliff). Another chapter or a directed run: held, as before
	const bool bBeforeScene = !Mode.IsValid() || Mode->GetChapter() != 1 || Mode->GetStage() == ELGStage::Directed
		|| LGM::HeldBeforeTheScene(static_cast<LGCore::Flow::EStage>(static_cast<int>(Mode->GetStage())));
	if ((bScene && !Scene.Holds()) || (bMandir && !bAltar && bBeforeScene))
	{
		const FVector L = A->GetActorLocation();
		// (Mahadev's open court: the hall's far line binds before the hall only, not on the lane or in the court behind it)
		const bool bFree = bScene && bShiva && Scene.Stage == LGM::EStage::BladesTaken && !LGCore::Shiva::HallLineBinds(L.Y / 100.0, -L.X / 100.0);
		const double Z = -L.X / 100.0, Z2 = bFree ? Z : bScene ? Scene.ConfineZ(Z) : LGM::BeforeTheScene(Z);
		if (FMath::Abs(Z2 - Z) > 1e-4)
		{
			LGSolid::SweepTo(A, FVector(-Z2 * 100.0, L.Y, L.Z));
			if (UCharacterMovementComponent* Move = A->GetCharacterMovement()) Move->Velocity.X = 0.0;
		}
	}
}

// the laying's first frame, which is its cut's (ApplyLens comes later in the same tick): he stands on the threshold's spot
// and faces the door, and the play lens is turned to the hall behind him, so that the way back to it is a short one
void ULGMandir::PlaceForLaying(ALGCharacter* A)
{
	const FVector Was = A->GetActorLocation(), Spot = LG::FromJs(MP::LayStandAt.X, 0.0, MP::LayStandAt.Z);
	const FRotator Door(0.f, 0.f, 0.f);
	if (!LGSolid::Place(A, FVector(Spot.X, Spot.Y, Was.Z), &Door, 60.f)) A->SetActorRotation(Door);
	if (AController* C = A->GetController()) C->SetControlRotation(FRotator(MP::LayViewPitchDeg, 0.0, 0.0));
	const FVector Now = A->GetActorLocation();
	UE_LOG(LogLastGod, Log, TEXT("Mandir: the laying, from JS (%.2f, f %.2f) to (%.2f, f %.2f), %.2f m off the threshold's spot"),
		Was.Y / 100.0, MP::FOf(-Was.X / 100.0), Now.Y / 100.0, MP::FOf(-Now.X / 100.0), FVector::Dist2D(Now, Spot) / 100.0);
}

// the two blades in the laying at the threshold. In its cut everything he lays down is on the floor (SetWeaponsLaid: the
// hammer stays there), but for the blades: they are in his hands until he bends down with them (Plan::PropsAt). From then on each
// goes down with the hand that held it, turning flat, and is on its place LayDownSeconds later, as his hands are lowest
void ULGMandir::LayBlades(ALGCharacter* A, bool bLaying)
{
	ULGTetherComponent* T = A->GetTethers();
	const USkeletalMeshComponent* Body = A->GetMesh();
	if (!bLaying || !T || !Body || !A->HasTethers() || A->LaidProps.Num() < 2 || !IsValid(A->LaidProps[0]) || !IsValid(A->LaidProps[1])) { LayStep = ELayStep::None; return; }
	const FVector Hand[2] = { Body->GetSocketLocation(TEXT("hand_r")), Body->GetSocketLocation(TEXT("hand_l")) };   // (as the tethers count them)
	if (LayStep == ELayStep::None)
	{
		for (int32 H = 0; H < 2; ++H)
		{
			LaidAt[H] = A->LaidProps[H]->GetComponentTransform();   // (LayAside: each on the side of the hand that lays it)
			LaidHand[H] = Hand[H];
			A->LaidProps[H]->SetVisibility(false);
		}
		A->SceneHands(false);
		LayStep = ELayStep::InHand;
	}
	if (LayStep == ELayStep::InHand && Scene.BladesOnFloor())
	{
		for (int32 H = 0; H < 2; ++H)
		{
			LaidFrom[H] = T->BrandTransform(H);
			A->LaidProps[H]->SetVisibility(true);
		}
		A->SceneHands(true);
		LayStep = ELayStep::Down;
	}
	// (a blade he holds is put into his hand after the picture's pose: where it was last, it was in the hand of the picture before)
	if (LayStep == ELayStep::InHand) for (int32 H = 0; H < 2; ++H) LaidHand[H] = Hand[H];
	if (LayStep != ELayStep::Down) return;
	// (they turn flat first and come down last, so that no point of one goes through the floor on the way)
	const float U = (Scene.T - MP::PropsAt) / MP::LayDownSeconds, E = Ease(U);
	for (int32 H = 0; H < 2; ++H)
	{
		const FTransform& From = LaidFrom[H];
		const FTransform& To = LaidAt[H];
		const FVector Held = From.GetLocation() + Hand[H] - LaidHand[H];
		FVector L = FMath::Lerp(Held, To.GetLocation(), E);
		L.Z = FMath::Lerp(Held.Z, To.GetLocation().Z, E * E);
		A->LaidProps[H]->SetWorldTransform(FTransform(FQuat::Slerp(From.GetRotation(), To.GetRotation(), 1.f - (1.f - E) * (1.f - E)), L, FMath::Lerp(From.GetScale3D(), To.GetScale3D(), E)));
	}
	if (U >= 1.f) LayStep = ELayStep::Lain;
}

void ULGMandir::KeepFoesOff()
{
	// no foe stands inside either place (LGCore::Mandir::KeepFoeOff): one found there is put on the nearest edge, as the
	// play bounds put back a body found outside them (a held foe is Arin's to place)
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
	{
		ALGEnemy* E = *It;
		if (!IsValid(E) || E->IsDead() || E->IsHeld()) continue;
		const FVector P = E->GetActorLocation();
		double X = 0.0, Z = 0.0;
		if (!LGM::KeepFoeOff(P.Y / 100.0, -P.X / 100.0, bMandir, bSthan, X, Z)) continue;
		E->SetActorLocation(FVector(-Z * 100.0, X * 100.0, P.Z), false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Move = E->GetCharacterMovement()) Move->Velocity = FVector(0.f, 0.f, Move->Velocity.Z);
	}
}

void ULGMandir::ApplyLens(LGM::ELens Want)
{
	ALGCharacter* A = Arin();
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!A || !PC || Want == LensNow) return;
	const LGM::ELens Was = LensNow;
	LensNow = Want;
	// the sthan's bow: the picture there is and the one to come, both as the engine blends them; an ease that would lose
	// him on the way (the player had turned the lens round to his face) is a cut (LGCore::Mandir::Sthan::EaseKeepsHim)
	const FVector ArinAt = A->GetActorLocation() - FVector(0, 0, A->GetSimpleCollisionHalfHeight());
	const LGM::FPoint Feet = { ArinAt.Y / 100.0, -ArinAt.X / 100.0, ArinAt.Z / 100.0 };
	auto ViewOf = [](const FMinimalViewInfo& V)
	{
		auto Js = [](const FVector& P) { return LGM::FPoint{ P.Y / 100.0, -P.X / 100.0, P.Z / 100.0 }; };
		LGM::Sthan::FView O;
		O.Lens = { Js(V.Location), Js(V.Location + V.Rotation.Vector() * 500.0) };
		O.VerticalDeg = LGM::LensVerticalDeg(V.FOV, V.AspectRatio > 0.f ? V.AspectRatio : 16.0 / 9.0);
		return O;
	};
	auto SthanEase = [&](const LGM::Sthan::FView& From, const LGM::Sthan::FView& To, float Seconds)
	{
		FVector2D Size(16.0, 9.0);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
		return LGM::Sthan::EaseKeepsHim(From, To, Feet, Size.Y > 1.0 ? Size.X / Size.Y : 16.0 / 9.0) ? Seconds : 0.f;
	};
	UE_LOG(LogLastGod, Log, TEXT("Mandir: lens %d -> %d"), static_cast<int32>(Was), static_cast<int32>(Want));
	switch (Want)
	{
	case LGM::ELens::Play:
		// (back behind him: from the lens beyond the fire, a cut; from the laying's, A1 or the sthan's lens, an ease; from the cow's,
		// a short one)
		if (Was == LGM::ELens::Pranam || Was == LGM::ELens::A1 || Was == LGM::ELens::V || Was == LGM::ELens::Sthan || Was == LGM::ELens::Feed)
		{
			float Out = Was == LGM::ELens::V ? 0.f : Was == LGM::ELens::Feed ? MP::FeedLensBlendSeconds : 0.8f;
			if (Was == LGM::ELens::Sthan && PC->PlayerCameraManager)
			{
				FMinimalViewInfo Behind;
				A->CalcCamera(0.f, Behind);
				Out = SthanEase(ViewOf(PC->PlayerCameraManager->GetCameraCacheView()), ViewOf(Behind), MP::SthanLensOutSeconds);
			}
			PC->SetViewTargetWithBlend(A, Out);
		}
		break;
	default:
	{
		LGM::FLens P;
		// (the cow's: from where he stood to feed her, LGCore::Mandir::Court::FSthanCourt::FeedLens)
		// (fed from her shoulder, where he would stand before her head from both of its points, it has none,
		// FeedLensHidden: the play lens stays, or comes back if another was up)
		if (!(Want == LGM::ELens::Feed ? SthanCourt.FeedLens(P, SthanGroundY) : LGM::LensPoints(Want, P, SthanGroundY)))
		{
			if (Want == LGM::ELens::Feed && Was != LGM::ELens::Play) PC->SetViewTargetWithBlend(A, MP::FeedLensBlendSeconds);
			break;
		}
		// (the sthan's bow: from where he kneels)
		if (Want == LGM::ELens::Sthan) P = LGM::Sthan::BowLens(Feet, SthanGroundY);
		if (!Lens)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Lens = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SP);
			if (Lens && Lens->GetCameraComponent()) Lens->GetCameraComponent()->SetConstraintAspectRatio(false);
		}
		if (!Lens) break;
		const FVector From = Ue(P.At), To = Ue(P.Aim);
		Lens->SetActorLocationAndRotation(From, (To - From).Rotation());
		if (UCameraComponent* C = Lens->GetCameraComponent())
		{
			// (the laying's, the cow's lens and the sthan's bow: 52 degrees top to bottom on any screen, 9:16 too (LGCore::Mandir::LensFieldOfView:
			// the engine keeps the vertical of FieldOfView at the camera's own 16:9). The others take the play lens's own)
			C->SetAspectRatio(16.f / 9.f);
			C->SetFieldOfView(Want == LGM::ELens::Pranam || Want == LGM::ELens::Feed || Want == LGM::ELens::Sthan ? static_cast<float>(LGM::LensFieldOfView(MP::LensFovDeg)) : A->GetLensFov());
		}
		// (onto the murti an ease from behind him; from A1 to the lamps a cut, and onto the laying; onto the cow a short ease)
		float In = Was == LGM::ELens::A1 || Want == LGM::ELens::Pranam ? 0.f : Want == LGM::ELens::Feed ? MP::FeedLensBlendSeconds : 1.2f;
		if (Want == LGM::ELens::Sthan && PC->PlayerCameraManager)
		{
			LGM::Sthan::FView Bow;
			Bow.Lens = P;
			In = SthanEase(ViewOf(PC->PlayerCameraManager->GetCameraCacheView()), Bow, MP::SthanLensInSeconds);
		}
		PC->SetViewTargetWithBlend(Lens, In, VTBlend_EaseInOut, 2.f);
		// (the laying's cut is told as one: what changes on him in it asks for this, LGBareFeetRuntime.h)
		if (Want == LGM::ELens::Pranam && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		break;
	}
	}
}

void ULGMandir::ApplyWords()
{
	const bool bLine = bAltar && Scene.Act == LGM::EAct::Voice && LineT >= 0.f && LineT < Scene.VoiceSeconds, bPranam = bAltar && !bLine && PranamT >= 0.f;
	const UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	bool bOn = (bLine || bPranam) && PC && CVarTempleWords.GetValueOnGameThread() != 0;
	if (bOn && W->GetGameInstance())
		if (const ULGSaveSubsystem* Saves = W->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>())
			if (const ULGSettingsSave* S = Saves->GetSettings()) bOn = S->bSubtitles;
#if !UE_BUILD_SHIPPING // (captures with no HUD)
	static const bool bNoHud = FParse::Param(LGLaunch::Line(), TEXT("devNoHUD"));
	bOn &= !bNoHud;
#endif
	// (never over a murti: the hall's is beyond the open doors as he says his Pranam)
	if (bOn && bPranam) bOn = !MurtiCovers(PC, FBox2D(FVector2D(0.38f, 0.88f), FVector2D(0.62f, 0.98f)));
	if (!bOn)
	{
		if (Words) Words->Say(FString(), nullptr, 0.f, false);
		return;
	}
	if (!Words)
	{
		Words = CreateWidget<ULGTempleWords>(PC, ULGTempleWords::StaticClass(), TEXT("LGTempleWords"));
		// (over the HUD and the phone layer at 5, under the menus at 10)
		if (!Words) return;
		Words->AddToViewport(6);
	}
	FString Text(bLine ? LineWords : PranamWords);
	const TSharedPtr<const FCompositeFont> Face = ULGHudWidget::HindiLine(W, bLine ? FString(LineVoiceName()) : FString(UTF8_TO_TCHAR(LGCore::Darshan::Line::Voice)), Text);
	const float T = bLine ? LineT : PranamT, For = bLine ? Scene.VoiceSeconds : LGCore::Darshan::Line::SubtitleSeconds;
	Words->Say(Text, Face, FMath::Clamp(T * 3.f, 0.f, 1.f) * FMath::Clamp((For - T) * 3.f, 0.f, 1.f), LGM::WordsAtTop(LensNow));
}

void ULGMandir::HideHud(bool bHide)
{
	if (bHide == bHudHidden) return;
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	UUserWidget* HudWidget = Hud ? Hud->GetWidget() : nullptr;
	bHudHidden = bHide;
	if (!HudWidget) return;
	if (bHide) { HudOpacity = HudWidget->GetRenderOpacity(); HudWidget->SetRenderOpacity(0.f); }
	else HudWidget->SetRenderOpacity(HudOpacity);
}

void ULGMandir::Shutdown()
{
	StopLine();
	StopPranam(0.f);
	bShivaHush = false;
	TickShivaSound(10.f, LGCore::Shiva::FHeard(), false);
	HideHud(false);
	if (Words) { Words->RemoveFromParent(); Words = nullptr; }
	if (ALGCharacter* A = Arin())
	{
		A->SetSheathed(false);
		A->SetWalkOnly(false);
		if (bKneeling) LGAnim::Stop(A, ALGGameMode::AwakeningKneel(), 0.1f);
		if (bHeldCine) A->SetCinematic(false);
		A->SetHolyHands(false);
		BareFoot.End(A);
	}
	bKneeling = bHeldCine = false;
	if (Lens) { Lens->Destroy(); Lens = nullptr; }
}

// ---------------- over the picture ----------------
bool ULGMandir::MurtiCovers(const APlayerController* PC, const FBox2D& Rect) const
{
	if (!PC || !PC->PlayerCameraManager) return false;
	int32 SX = 0, SY = 0;
	PC->GetViewportSize(SX, SY);
	if (SX < 2 || SY < 2) return false;
	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	for (const TWeakObjectPtr<AActor>& Murti : { MurtiB, SthanMurti, ShivaMurti })
	{
		if (!Murti.IsValid() || Murti->IsHidden()) continue;
		if (Murti == MurtiB && Scene.DoorsOpen() <= 0.f) continue; // (behind the shut doors)
		// (Mahadev in his open court by his outline: his mesh has no collision, so the bounds read below are empty for him)
		if (Murti == ShivaMurti)
		{
			if (ShivaCovers(PC, Rect)) return true;
			continue;
		}
		FVector O, E;
		Murti->GetActorBounds(true, O, E);
		if (FVector::Dist(O, CamLoc) > 6000.f) continue;
		FBox2D Box(ForceInit);
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Corner = O + E * FVector((K & 1) ? 1 : -1, (K & 2) ? 1 : -1, (K & 4) ? 1 : -1);
			FVector2D P;
			if (FVector::DotProduct(Fwd, Corner - CamLoc) < 10.f || !PC->ProjectWorldLocationToScreen(Corner, P, true)) continue;
			Box += FVector2D(P.X / SX, P.Y / SY);
		}
		if (Box.bIsValid && Box.ExpandBy(0.02f).Intersect(Rect)) return true;
	}
	return false;
}

void ULGMandir::DrawHud(AHUD* Hud, UCanvas* C) const
{
	if (!Hud || !C) return;
	APlayerController* PC = Hud->GetOwningPlayerController();
	if (!PC) return;
	const float W = C->ClipX, H = C->ClipY, Ui = H / 720.f;
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	// the mark: a ring where the next tap is, its hold filling round inside it. Never over a murti: a mark whose ring
	// would touch a murti's outline on the screen is not drawn
	FVector At;
	float Fill = 0.f;
	bool bHold = false;
	if (Mark(At, Fill, bHold))
	{
		FVector CamLoc;
		FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		if (FVector::DotProduct(CamRot.Vector(), At - CamLoc) > 50.f)
		{
			const FVector S = C->Project(At);
			const float R = 15.f * Ui;
			bool bOver = S.X < 0.f || S.Y < 0.f || S.X > W || S.Y > H;
			for (const TWeakObjectPtr<AActor>& Murti : { MurtiB, SthanMurti, ShivaMurti })
			{
				if (bOver || !Murti.IsValid()) continue;
				if (Murti == MurtiB && Scene.DoorsOpen() <= 0.f) continue; // (behind the shut doors)
				FVector O, E;
				Murti->GetActorBounds(true, O, E);
				FBox2D Box(ForceInit);
				for (int32 K = 0; K < 8; ++K)
				{
					const FVector Corner = O + E * FVector((K & 1) ? 1 : -1, (K & 2) ? 1 : -1, (K & 4) ? 1 : -1);
					if (FVector::DotProduct(CamRot.Vector(), Corner - CamLoc) < 10.f) continue;
					const FVector P = C->Project(Corner);
					Box += FVector2D(P.X, P.Y);
				}
				if (Box.bIsValid && Box.ExpandBy(R * 1.5f).IsInside(FVector2D(S.X, S.Y))) bOver = true;
			}
			if (!bOver)
			{
				const float Pulse = 0.75f + 0.25f * FMath::Sin(Now * 3.2f);
				const FLinearColor Ring(1.f, 0.86f, 0.62f, 0.85f * Pulse);
				const int32 N = 28;
				for (int32 K = 0; K < N; ++K)
				{
					const float A0 = 2.f * UE_PI * K / N, A1 = 2.f * UE_PI * (K + 1) / N;
					C->K2_DrawLine(FVector2D(S.X + R * FMath::Cos(A0), S.Y + R * FMath::Sin(A0)), FVector2D(S.X + R * FMath::Cos(A1), S.Y + R * FMath::Sin(A1)), FMath::Max(1.5f, 2.f * Ui), Ring);
				}
				// a dot in the middle of a tap's ring; the hold's arc round from the top
				if (!bHold) C->K2_DrawLine(FVector2D(S.X - 2.f * Ui, S.Y), FVector2D(S.X + 2.f * Ui, S.Y), 4.f * Ui, Ring);
				else if (Fill > 0.f)
				{
					const float Ri = R * 0.68f;
					const int32 M = FMath::Max(1, FMath::RoundToInt(N * Fill));
					for (int32 K = 0; K < M; ++K)
					{
						const float A0 = -0.5f * UE_PI + 2.f * UE_PI * K / N, A1 = -0.5f * UE_PI + 2.f * UE_PI * FMath::Min(K + 1.f, N * Fill) / N;
						C->K2_DrawLine(FVector2D(S.X + Ri * FMath::Cos(A0), S.Y + Ri * FMath::Sin(A0)), FVector2D(S.X + Ri * FMath::Cos(A1), S.Y + Ri * FMath::Sin(A1)), 4.f * Ui, FLinearColor(1.f, 0.62f, 0.25f, 0.95f));
					}
				}
			}
		}
	}
	// the skip: a thin bar in the lower right corner while a settle or the voice line can be skipped (no words)
	const bool bSkippable = (bAltar && (Scene.Act == LGM::EAct::BowSettle || Scene.Act == LGM::EAct::Voice)) || Sthan.Holds();
	if (bSkippable)
	{
		const float SkipFill = Sthan.Holds() ? Sthan.SkipFill() : Scene.SkipFill();
		const float BW = 140.f * Ui, BX = W - 40.f * Ui - BW, BY = H - 36.f * Ui;
		C->K2_DrawLine(FVector2D(BX, BY), FVector2D(BX + BW, BY), 3.f * Ui, FLinearColor(0.78f, 0.75f, 0.68f, 0.22f));
		if (SkipFill > 0.f) C->K2_DrawLine(FVector2D(BX, BY), FVector2D(BX + BW * FMath::Clamp(SkipFill, 0.f, 1.f), BY), 3.f * Ui, FLinearColor(1.f, 0.62f, 0.25f, 0.9f));
	}
	// the voice line's words in the lower third (Settings > Subtitles), while the lens is on the lamps
	// (these and his Pranam under them are on the subtitle's plate and in the player's language: ApplyWords)
	const bool bLetters = bAltar && CVarTempleWords.GetValueOnGameThread() == 0;
	if (bLetters && Scene.Act == LGM::EAct::Voice && LineT >= 0.f && LineT < Scene.VoiceSeconds)
	{
		bool bWords = true;
		if (const ULGSaveSubsystem* Saves = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			if (const ULGSettingsSave* S = Saves->GetSettings()) bWords = S->bSubtitles;
		if (bWords)
		{
			const float Alpha = FMath::Clamp(LineT * 3.f, 0.f, 1.f) * FMath::Clamp((Scene.VoiceSeconds - LineT) * 3.f, 0.f, 1.f);
			UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
			FCanvasTextItem Item(FVector2D(W * 0.5f, H * 0.80f), FText::FromString(LineWords), Font, FLinearColor(0.95f, 0.91f, 0.84f, Alpha));
			Item.Scale = FVector2D(1.15f * Ui * (LGTouch::IsOn() ? 1.2f : 1.f));
			Item.bCentreX = true;
			Item.bOutlined = true;
			Item.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f * Alpha);
			C->DrawItem(Item);
		}
	}
	// his "Pranam, Prabhu" on the threshold's kneel, in the same place and face, for the darshan's time; never over a
	// murti (the hall's is beyond the open doors in this lens)
	if (bLetters && PranamT >= 0.f)
	{
		bool bWords = true;
		if (const ULGSaveSubsystem* Saves = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
			if (const ULGSettingsSave* S = Saves->GetSettings()) bWords = S->bSubtitles;
		if (bWords && !MurtiCovers(PC, FBox2D(FVector2D(0.34f, 0.75f), FVector2D(0.66f, 0.86f))))
		{
			const float Alpha = FMath::Clamp(PranamT * 3.f, 0.f, 1.f) * FMath::Clamp((LGCore::Darshan::Line::SubtitleSeconds - PranamT) * 3.f, 0.f, 1.f);
			UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
			FCanvasTextItem Item(FVector2D(W * 0.5f, H * 0.80f), FText::FromString(PranamWords), Font, FLinearColor(0.95f, 0.91f, 0.84f, Alpha));
			Item.Scale = FVector2D(1.15f * Ui * (LGTouch::IsOn() ? 1.2f : 1.f));
			Item.bCentreX = true;
			Item.bOutlined = true;
			Item.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f * Alpha);
			C->DrawItem(Item);
		}
	}
	// Mahadev's open court: his words at its gate (LGShivaRuntime.cpp)
	DrawShivaLine(PC, C);
}

// ---------------- Arin's side ----------------
void ALGCharacter::SetSheathed(bool bOn)
{
	if (bOn == bSheathed) return;
	bSheathed = bOn;
	if (bOn)
	{
		// the hammer put away as a chain move puts it away; nothing half done is left in his hands
		if (bHammerOut) { HammerCombo.Cancel(); bHammerHeavyDown = false; bHammerOut = false; }
		if (Combo) Combo->Interrupt();
		bGuard = false;
	}
	UpdateWeaponVisuals();
	CarryHammer(0.f);
	UE_LOG(LogLastGod, Log, TEXT("Mandir: blades %s"), bOn ? TEXT("sheathed") : TEXT("his again"));
}

float ALGCharacter::GetLensFov() const
{
	return Camera ? Camera->FieldOfView : 90.f;
}

// ---------------- the game mode's side ----------------
ULGMandir* ALGGameMode::GetMandir()
{
	if (!Mandir && !bMandirTried && Chapter == 1 && ULGMandir::SwitchOn())
	{
		bMandirTried = true;
		Mandir = NewObject<ULGMandir>(this, TEXT("Mandir"));
		if (!Mandir->Init(this)) Mandir = nullptr;
		else if (const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr; Saves && Saves->GetSave() && !LGMandirWalk::Active())
			Mandir->SetSthanBowed(Saves->GetSave()->bSthanBowed);
	}
	return Mandir;
}

LGM::FSaved ALGGameMode::SavedMandir() const
{
	LGM::FSaved S;
	if (LGMandirWalk::Active()) return S;
	if (const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr)
		if (const ULGSaveGame* G = Saves->GetSave())
		{
			S.Stage = static_cast<uint8>(G->MandirStage);
			S.Lamps = static_cast<uint8>(G->MandirLamps);
			S.bRewards = G->bMandirRewards;
		}
	return S;
}

bool ALGGameMode::MandirDoneBefore() const
{
	// (LGCore::Mandir::PastItBefore): a save from before the mandir that had already gone past the shrine
	if (LGMandirWalk::Active()) return false;
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	const ULGSaveGame* G = Saves ? Saves->GetSave() : nullptr;
	return G && LGM::PastItBefore(SavedMandir(), G->MandirVersion, G->bDarshanSeen, G->bDarshanAttempted, G->Reached);
}

bool ALGGameMode::BowHoldTakes(bool bPressed)
{
	return Mandir && Mandir->BowHoldTakes(bPressed);
}

bool ALGGameMode::BowHoldOffered() const
{
	return Mandir && Mandir->BowOffered() != ULGMandir::EBow::None;
}

bool ALGGameMode::MandirOffers() const
{
	return Mandir && Mandir->Offers();
}

bool ALGGameMode::TakeSecondLife()
{
	// his first death in the chapter after the mandir, by a blow: back on his feet with SecondLifeHealth, once
	ALGCharacter* A = GetArin();
	if (Chapter != 2 || !A || !A->GetHealth() || !A->GetHealth()->IsDead()) return false;
	ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (!Saves || !Saves->TakeSecondLife(!IsAutomated() && ShotsDir.IsEmpty())) return false;
	A->GetHealth()->StandBackUp(LGM::Plan::SecondLifeHealth);
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The fire raises you"), ULGProgressSubsystem::Ember, 2.6f);
	LGEventsRuntime::StageReached(Chapter, TEXT("mandir_second_life"));
	UE_LOG(LogLastGod, Log, TEXT("Mandir: the second life spent, Arin up at %.0f%%"), LGM::Plan::SecondLifeHealth * 100.f);
	return true;
}

// ---------------- the scripted walk and its capture ----------------
#if !UE_BUILD_SHIPPING // store builds carry no test writers (Tools/shipping_strip_gate.py)
namespace
{
	struct FWalk
	{
		FString Dir;
		bool bSthan = false;
		int32 Step = 0;
		float T = 0.f;          // seconds in this step
		float Clock = 0.f;      // seconds since the walk began
		float Stuck = 0.f;
		int32 Stucks = 0;
		FVector LastAt = FVector::ZeroVector;
		bool bStarted = false, bRecording = false, bQuit = false;
		int32 Frame = 0;
		FString PendingStill;
		FDelegateHandle Shot;
		float Yaw = 0.f, Pitch = -8.f;
		double HoldLowF = 0.0, HoldHighF = 0.0, HoldLowX = 0.0;   // ExitHold: where he stood, at its extremes
		FString Log;
		void Note(const FString& Line)
		{
			const FString L = FString::Printf(TEXT("%7.2f  %s"), Clock, *Line);
			UE_LOG(LogLastGod, Log, TEXT("MandirWalk: %s"), *L);
			Log += L + LINE_TERMINATOR;
		}
		// the script ends here: recording stops, the log is written and the game quits on the next frame
		void Abort() { bRecording = false; bAborted = true; Step = TNumericLimits<int32>::Max() - 1; }
		bool bAborted = false;
	};
	FWalk* Walk = nullptr;
	// (about 190 KB a frame at 720p: three minutes of frames are about 1 GB)
	constexpr int32 MaxFrames = 30 * 180;

	void OnShot(int32 W, int32 H, const TArray<FColor>& Pixels)
	{
		if (!Walk || Pixels.Num() != W * H) return;
		const FImageView View(Pixels.GetData(), W, H);
		if (!Walk->PendingStill.IsEmpty())
		{
			const FString Path = FPaths::Combine(Walk->Dir, Walk->PendingStill + TEXT(".png"));
			FImageUtils::SaveImageByExtension(*Path, View);
			Walk->Note(FString::Printf(TEXT("still %s (%dx%d)"), *Path, W, H));
			Walk->PendingStill.Empty();
		}
		if (Walk->bRecording && Walk->Frame >= MaxFrames) { Walk->Note(TEXT("ABORTED: three minutes of frames")); Walk->Abort(); }
		if (Walk->bRecording)
		{
			// (the first frame's place on the audio clock: with -devAudioQA its mix.wav starts at master_clock0, so the frames
			// and the game's own sound are put together at the right offset)
			if (Walk->Frame == 0)
				if (FAudioDevice* Dev = GEngine ? GEngine->GetMainAudioDeviceRaw() : nullptr)
					Walk->Note(FString::Printf(TEXT("first frame: frame counter %llu, audio clock %.4f"), static_cast<unsigned long long>(GFrameCounter), Dev->GetAudioClock()));
			TArray64<uint8> Jpg;
			if (FImageUtils::CompressImage(Jpg, TEXT("jpg"), View, 88))
				FFileHelper::SaveArrayToFile(Jpg, *FPaths::Combine(Walk->Dir, TEXT("frames"), FString::Printf(TEXT("f%05d.jpg"), Walk->Frame++)));
		}
	}

	ALGCharacter* WalkArin(ALGGameMode* Mode) { return Cast<ALGCharacter>(UGameplayStatics::GetPlayerPawn(Mode, 0)); }
	double JsX(const AActor* A) { return A->GetActorLocation().Y / 100.0; }
	double JsZ(const AActor* A) { return -A->GetActorLocation().X / 100.0; }

	// the control's yaw eased toward a wanted one (the play lens follows it)
	void Steer(ALGGameMode* Mode, float WantYaw, float WantPitch, float Dt, float Rate = 200.f)
	{
		APlayerController* PC = UGameplayStatics::GetPlayerController(Mode, 0);
		if (!PC) return;
		const float D = FMath::FindDeltaAngleDegrees(Walk->Yaw, WantYaw);
		Walk->Yaw += FMath::Clamp(D, -Rate * Dt, Rate * Dt);
		Walk->Pitch = FMath::FInterpTo(Walk->Pitch, WantPitch, Dt, 4.f);
		PC->SetControlRotation(FRotator(Walk->Pitch, Walk->Yaw, 0.f));
	}

	// one step of the walk: true when it is done
	using FAct = TFunction<bool(ALGGameMode*, ALGCharacter*, float)>;

	// Done (optional): the way ends as soon as it says so, wherever he is (the exit line: past it the chapter goes on and its
	// film takes the lens; play-3 walked on 0.7 m under it and was stuck twice)
	FAct WalkTo(double X, double F, bool bWalkPace, double Near = 0.3, TFunction<bool(const ULGMandir*)> Done = nullptr)
	{
		return [X, F, bWalkPace, Near, Done](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			const double Z = MP::ZOf(F);
			const double Dx = X - JsX(A), Dz = Z - JsZ(A);
			const double D = FMath::Sqrt(Dx * Dx + Dz * Dz);
			if (Walk->T == 0.f) { if (bWalkPace) A->BotPress(TEXT("IA_Walk")); Walk->Stuck = 0.f; Walk->Stucks = 0; Walk->LastAt = A->GetActorLocation(); }
			const ULGMandir* M = Done ? Mode->FindMandir() : nullptr;
			const bool bDone = M && Done(M);
			if (D < Near || bDone)
			{
				A->BotMove(FVector2D::ZeroVector);
				if (bWalkPace) A->BotRelease(TEXT("IA_Walk"));
				if (bDone) Walk->Note(FString::Printf(TEXT("there at JS (%.2f, f %.2f), %.2f m short of (%.2f, f %.2f): the way's end said so"), JsX(A), MP::FOf(JsZ(A)), D, X, F));
				return true;
			}
			// (UE: x = -z, y = x)
			const float Want = FMath::RadiansToDegrees(FMath::Atan2(Dx, -Dz));
			Steer(Mode, Want, -8.f, Dt);
			// more than 60 degrees off, he turns where he stands before walking. Walking while the view turned at its
			// capped rate, he circled a near point and never came within Near: pass 2's "stuck" spot by the left wall
			// (-8.44, f 3.54) was that circle (no STUCK note, he never stood still), not the wall
			const bool bTurn = FMath::Abs(FMath::FindDeltaAngleDegrees(Walk->Yaw, Want)) > 60.f;
			A->BotMove(FVector2D(0.f, bTurn ? 0.f : D < 0.8 ? 0.45f : 1.f));
			if (bTurn) { Walk->Stuck = 0.f; Walk->LastAt = A->GetActorLocation(); }
			if (Walk->T > 15.f)
			{
				Walk->Note(FString::Printf(TEXT("NOT REACHED in 15 s: at JS (%.2f, f %.2f) on the way to (%.2f, f %.2f): placed there"), JsX(A), MP::FOf(JsZ(A)), X, F));
				Mode->PlaceArinJs(X, Z, Want, true);
				A->BotMove(FVector2D::ZeroVector);
				if (bWalkPace) A->BotRelease(TEXT("IA_Walk"));
				return true;
			}
			Walk->Stuck += Dt;
			if (Walk->Stuck > 1.5f)
			{
				const double Moved = FVector::Dist2D(A->GetActorLocation(), Walk->LastAt);
				Walk->Stuck = 0.f;
				Walk->LastAt = A->GetActorLocation();
				if (Moved < 30.0)
				{
					Walk->Note(FString::Printf(TEXT("STUCK at JS (%.2f, %.2f) on the way to (%.2f, f %.2f): placed there"), JsX(A), JsZ(A), X, F));
					Mode->PlaceArinJs(X, Z, Want, true);
					// (a second time on the same way: something holds him there; the run stops rather than loop)
					if (++Walk->Stucks >= 2) { Walk->Note(TEXT("ABORTED: stuck twice on one way")); Walk->Abort(); return true; }
				}
			}
			return false;
		};
	}
	// a corner of the courtyard walked into: toward (X, F) until he is there, stops moving for a second, or eight seconds
	// pass; never placed. Notes where he stopped, how far short, and whether that is still inside the court's walls
	FAct Probe(double X, double F, const TCHAR* Name)
	{
		const FString N(Name);
		return [X, F, N](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			const double Z = MP::ZOf(F);
			const double Dx = X - JsX(A), Dz = Z - JsZ(A);
			const double D = FMath::Sqrt(Dx * Dx + Dz * Dz);
			if (Walk->T == 0.f) { Walk->Stuck = 0.f; Walk->LastAt = A->GetActorLocation(); }
			Walk->Stuck += Dt;
			bool bStill = false;
			if (Walk->Stuck > 1.f)
			{
				bStill = FVector::Dist2D(A->GetActorLocation(), Walk->LastAt) < 5.0;
				Walk->Stuck = 0.f;
				Walk->LastAt = A->GetActorLocation();
			}
			if (D < 0.25 || bStill || Walk->T > 8.f)
			{
				A->BotMove(FVector2D::ZeroVector);
				const double Ax = JsX(A), Af = MP::FOf(JsZ(A));
				const bool bInside = FMath::Abs(Ax) < 9.0 && Af > MP::GateInsideF && Af < 29.4;
				Walk->Note(FString::Printf(TEXT("corner %s: stopped at JS (%.2f, f %.2f), %.2f m short of (%.2f, f %.2f), %s, feet %.2f"), *N, Ax, Af, D, X, F,
					bInside ? TEXT("inside the walls") : TEXT("OUTSIDE THE WALLS"), A->GetActorLocation().Z / 100.0 - A->GetSimpleCollisionHalfHeight() / 100.0));
				return true;
			}
			Steer(Mode, FMath::RadiansToDegrees(FMath::Atan2(Dx, -Dz)), -8.f, Dt);
			A->BotMove(FVector2D(0.f, 1.f));
			return false;
		};
	}
	FAct Face(float Yaw, float Pitch, float Seconds)
	{
		return [Yaw, Pitch, Seconds](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			Steer(Mode, Yaw, Pitch, Dt, 140.f);
			// (a step in the direction so he turns with the lens)
			if (Walk->T < 0.2f && FMath::Abs(FMath::FindDeltaAngleDegrees(A->GetActorRotation().Yaw, Yaw)) > 20.f) A->SetActorRotation(FRotator(0.f, Yaw, 0.f));
			return Walk->T >= Seconds;
		};
	}
	FAct Wait(float Seconds) { return [Seconds](ALGGameMode*, ALGCharacter*, float) { return Walk->T >= Seconds; }; }
	// (QA only, -devMandirWalkPush=closed|open|hall: the stick held toward (X, F) for Seconds, as a player leaning on the
	// doors or on the line he never passes would; never placed. Says where he is every two seconds. Read with the game log's
	// "Pit:" and "Fall:" lines: under a player's fall rules a roof read as a pit's wall would hop him back or end him here)
	FAct Push(double X, double F, float Seconds, const TCHAR* Name)
	{
		const FString N(Name);
		return [X, F, Seconds, N](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			const double Dx = X - JsX(A), Dz = MP::ZOf(F) - JsZ(A);
			const double Feet = A->GetActorLocation().Z / 100.0 - A->GetSimpleCollisionHalfHeight() / 100.0;
			const float Health = A->GetHealth() ? A->GetHealth()->GetHealth() : -1.f;
			if (Walk->T == 0.f) { Walk->Stuck = 0.f; Walk->Note(FString::Printf(TEXT("push %s: starts at JS (%.2f, f %.2f), feet %.2f, health %.0f"), *N, JsX(A), MP::FOf(JsZ(A)), Feet, Health)); }
			Steer(Mode, FMath::RadiansToDegrees(FMath::Atan2(Dx, -Dz)), -8.f, Dt);
			A->BotMove(FVector2D(0.f, 1.f));
			Walk->Stuck += Dt;
			if (Walk->Stuck >= 2.f)
			{
				Walk->Stuck = 0.f;
				Walk->Note(FString::Printf(TEXT("push %s: %.0f s, at JS (%.2f, f %.2f), feet %.2f, health %.0f"), *N, Walk->T, JsX(A), MP::FOf(JsZ(A)), Feet, Health));
			}
			if (Walk->T < Seconds) return false;
			A->BotMove(FVector2D::ZeroVector);
			Walk->Note(FString::Printf(TEXT("push %s: done after %.0f s at JS (%.2f, f %.2f), feet %.2f, health %.0f"), *N, Walk->T, JsX(A), MP::FOf(JsZ(A)), Feet, Health));
			return true;
		};
	}
	// -devMandirWalkThumb (with -devTouch): the walk's taps and holds are a thumb on the phone's own USE, through the touch layer as a
	// player's are. Every walk before, on the phones too, pressed E on Arin himself: a USE no thumb could bow with went unseen
	ULGTouchWidget* ThumbLayer(const ALGCharacter* A)
	{
		static const bool bThumb = FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkThumb"));
		const APlayerController* PC = bThumb ? Cast<APlayerController>(A->GetController()) : nullptr;
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		return Hud ? Hud->GetTouch() : nullptr;
	}
	// a finger down (Phase 0), moved (1) or lifted (2) at At on the layer (its own units)
	void Finger(const ALGCharacter* A, int32 Phase, uint32 Id, const FVector2D& At)
	{
		ULGTouchWidget* W = ThumbLayer(A);
		if (!W) return;
		const FGeometry& G = W->GetLastGeometry();
		const FVector2D Abs = G.LocalToAbsolute(At);
		W->HandleTouch(Phase, G, FPointerEvent(0u, Id, Abs, Abs, 1.f, Phase != 2, false, false));
	}
	int32 UseDisc(const ULGTouchWidget* W) { return W->FindControl(W->IsSimpleLayout() ? FName(TEXT("Pull")) : FName(TEXT("IA_Pull"))); }
	// (a new player's screen has no USE until something is in reach: LGCore::Wire::HudUseInReachOnly)
	bool UseShown(const ALGCharacter* A)
	{
		const ULGTouchWidget* W = ThumbLayer(A);
		const int32 I = W ? UseDisc(W) : -1;
		const UImage* Disc = W && W->GetControls().IsValidIndex(I) ? W->GetControls()[I].Fill : nullptr;
		return W && W->IsShowingControls() && Disc && Disc->GetVisibility() != ESlateVisibility::Collapsed;
	}
	void Interact(ALGCharacter* A, bool bDown)
	{
		ULGTouchWidget* W = ThumbLayer(A);
		if (!W) { if (bDown) A->BotPress(TEXT("IA_Pull")); else A->BotRelease(TEXT("IA_Pull")); return; }
		if (bDown && !UseShown(A)) Walk->Note(TEXT("THUMB FAIL: no USE on the screen"));
		Finger(A, bDown ? 0 : 2, 6u, W->ControlCentre(UseDisc(W)));
	}
	FAct Tap()
	{
		return [](ALGGameMode*, ALGCharacter* A, float)
		{
			if (Walk->T == 0.f) { Interact(A, true); return false; }
			if (ThumbLayer(A) && Walk->T < 0.08f) return false; // (a thumb's quick tap)
			Interact(A, false);
			return true;
		};
	}
	FAct Press() { return [](ALGGameMode*, ALGCharacter* A, float) { Interact(A, true); return true; }; }
	FAct Release() { return [](ALGGameMode*, ALGCharacter* A, float) { Interact(A, false); return true; }; }
	// a bow under that thumb, all of it: down a step before the bow's reach and in with it (the ring starts as the offer comes; on a
	// screen whose USE only comes with the offer, down as it comes), let go at half (the ring empties, nothing begins), then down for
	// 3 s (it fills and he bows). The ring is the one Mark draws
	FAct BowByThumb(const TCHAR* Name, double X, double F, float Seconds, TFunction<bool(const ULGMandir*)> Begun)
	{
		struct FHeld { int32 At = 0; float PressAt = 0.f, OfferAt = -1.f, RingAt = -1.f, LiftAt = 0.f, DownAt = 0.f, Half = 0.f, After = 0.f, Most = 0.f, BegunAt = -1.f; bool bNear = false, bThere = false, bEarly = false; };
		return [N = FString(Name), Seconds, Begun, Go = WalkTo(X, F, true, 0.25), H = FHeld()](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			const ULGMandir* M = Mode->FindMandir();
			if (!M) return true;
			const float T = Walk->T;
			const bool bOffer = M->BowOffered() != ULGMandir::EBow::None;
			FVector At; float Fill = 0.f; bool bHold = false;
			const float Ring = M->Mark(At, Fill, bHold) && bHold ? Fill : 0.f;
			if (!H.bThere) H.bThere = Go(Mode, A, Dt);
			if (bOffer && H.OfferAt < 0.f) H.OfferAt = T;
			if (H.At == 0)
			{
				if (T == 0.f) H.bNear = bOffer;
				if (ThumbLayer(A) && !UseShown(A) && T < 8.f) return false;
				H.PressAt = T; H.At = 1;
				Interact(A, true);
				return false;
			}
			if (H.At == 1)
			{
				if (Ring > 0.f && H.RingAt < 0.f) H.RingAt = T;
				if (Ring < 0.5f && T < 12.f) return false;
				H.Half = Ring; H.LiftAt = T; H.At = 2;
				Interact(A, false);
				return false;
			}
			if (H.At == 2)
			{
				H.After = FMath::Max(H.After, Ring);
				H.bEarly = H.bEarly || Begun(M);
				if (!H.bThere || T < H.LiftAt + 1.f) return false;
				H.DownAt = T; H.At = 3;
				Interact(A, true);
				return false;
			}
			H.Most = FMath::Max(H.Most, Ring);
			if (H.BegunAt < 0.f && Begun(M)) H.BegunAt = T - H.DownAt;
			if (T < H.DownAt + 3.f) return false;
			Interact(A, false);
			const ULGTouchWidget* W = ThumbLayer(A);
			const float Due = FMath::Max(H.OfferAt, H.PressAt);
			const bool bOk = W && !H.bNear && H.OfferAt >= 0.f && H.RingAt >= Due && H.RingAt - Due < 0.15f && H.Half < 0.6f && H.After == 0.f && !H.bEarly && H.Most > 0.9f && FMath::Abs(H.BegunAt - Seconds) < 0.15f;
			Walk->Note(FString::Printf(TEXT("THUMB %s: %s, %s: down %.2f s %s%s, its ring started %.2f s later; let go at %.2f of it, then %.2f, %s; held 3 s it filled to %.2f and he bowed %.2f s in"), bOk ? TEXT("ok") : TEXT("FAIL"), *N,
				!W ? TEXT("no touch layer") : W->IsSimpleLayout() ? TEXT("Simple") : TEXT("Classic"), FMath::Abs(H.OfferAt - H.PressAt), H.PressAt < H.OfferAt ? TEXT("before the bow was offered") : TEXT("after the offer (USE is on a new player's screen only from then)"), H.bNear ? TEXT(" (IT WAS ALREADY)") : TEXT(""), H.RingAt - Due, H.Half, H.After, H.bEarly ? TEXT("HE BOWED") : TEXT("nothing begun"), H.Most, H.BegunAt));
			return true;
		};
	}
	// a bow in a walk's script, he standing on its spot (X, F): E held Held seconds. With the thumb he goes back out of its reach first
	TArray<FAct> Bow(const TCHAR* Name, double X, double F, double BackX, double BackF, float Seconds, float Held, TFunction<bool(const ULGMandir*)> Begun)
	{
		if (FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkThumb"))) return { WalkTo(BackX, BackF, true, 0.15), Wait(0.3f), BowByThumb(Name, X, F, Seconds, Begun) };
		return { Press(), Wait(Held), Release() };
	}
	// -devMandirWalkPart=use: a quick tap on USE at what is no bow, wherever the run starts him: the chapter's nearest chest, Father at
	// the well (Chapter One's arrival), the hut's door (Chapter II at huts). Each must answer as it always did
	FString Reach(const ALGGameMode* Mode, const ALGCharacter* A)
	{
		FString P;
		if (const ULGProgressSubsystem* S = A->GetWorld()->GetSubsystem<ULGProgressSubsystem>()) S->NearestInteractable(A, &P);
		return P.IsEmpty() ? Mode->GetPrompt().ToString() : P;
	}
	FAct TapAt(const TCHAR* Name, TFunction<bool(ALGGameMode*, ALGCharacter*)> Answered)
	{
		struct FAt { int32 At = 0; float DownAt = 0.f; FString Prompt; bool bBefore = false; };
		return [N = FString(Name), Answered, H = FAt()](ALGGameMode* Mode, ALGCharacter* A, float) mutable
		{
			const float T = Walk->T;
			if (H.At == 0)
			{
				H.Prompt = Reach(Mode, A);
				if ((H.Prompt.IsEmpty() || A->IsCinematic() || T < 0.7f) && T < 6.f) return false;
				H.bBefore = Answered(Mode, A);
				Interact(A, true);
				H.At = 1; H.DownAt = T;
				return false;
			}
			if (H.At == 1 && T >= H.DownAt + 0.08f) { Interact(A, false); H.At = 2; }
			if (H.At == 1 || (!Answered(Mode, A) && T < H.DownAt + 2.f)) return false;
			const ULGTouchWidget* W = ThumbLayer(A);
			const bool bOk = !H.bBefore && !H.Prompt.IsEmpty() && Answered(Mode, A);
			Walk->Note(FString::Printf(TEXT("THUMB %s: a quick tap at %s, %s: <%s>, %s"), bOk ? TEXT("ok") : TEXT("FAIL"), *N, !W ? TEXT("E, no touch layer") : W->IsSimpleLayout() ? TEXT("Simple") : TEXT("Classic"), *H.Prompt,
				H.bBefore ? TEXT("ANSWERED ALREADY") : Answered(Mode, A) ? *FString::Printf(TEXT("answered %.2f s after the press"), T - H.DownAt) : TEXT("NO ANSWER in 2 s")));
			return true;
		};
	}
	// -devMandirWalkBlind: the same walk without one picture, for a phone or a tablet (a picture a frame slows the game its thumb is timed in)
	bool Blind()
	{
		static const bool bBlind = FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkBlind"));
		return bBlind;
	}
	// -devMandirWalkStills: its named stills and no picture a frame (a look at the light in one short run)
	bool StillsOnly()
	{
		static const bool bStills = FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkStills"));
		return bStills;
	}
	// -devOffscreenProbe (a run without a window): the chip made slow by many more pixels, then the game let 2, 10, 20 and again 2 frames
	// ahead of it (lg.OffscreenAhead). What each step took and the memory it ends with: the price of a frame that waits for the chip
	bool OffscreenProbe()
	{
		static const bool bProbe = FParse::Param(LGLaunch::Line(), TEXT("devOffscreenProbe"));
		return bProbe;
	}
	FAct Frames(const TCHAR* Command, int32 Count)
	{
		const FString C(Command);
		return [C, Count, N = 0, From = 0.0](ALGGameMode* Mode, ALGCharacter*, float) mutable
		{
			if (N++ == 0) { From = FPlatformTime::Seconds(); GEngine->Exec(Mode->GetWorld(), *C); }
			if (N <= Count) return false;
			Walk->Note(FString::Printf(TEXT("offscreen probe, %s: %d frames in %.1f s, %.2f GB"), *C, Count, FPlatformTime::Seconds() - From, static_cast<double>(FPlatformMemory::GetStats().UsedPhysical) / (1024.0 * 1024.0 * 1024.0)));
			return true;
		};
	}
	FAct Still(const TCHAR* Name)
	{
		const FString N(Name);
		return [N](ALGGameMode*, ALGCharacter*, float) { if (!Blind()) Walk->PendingStill = N; return true; };
	}
	// lg.ShivaKnobs: the last still again, <name>_k1 and on, one for each try, the bow's clock held meanwhile
	FAct Tries(const TCHAR* Name)
	{
		return [N = FString(Name), K = 0, All = -1, Left = 0, Held = 0.f](ALGGameMode* Mode, ALGCharacter*, float) mutable
		{
			ULGMandir* M = const_cast<ULGMandir*>(Mode->FindMandir());
			if (!M || Blind()) return true;
			if (All < 0) { All = M->PutShivaKnobs(0); Held = M->Shiva.T; }
			if (All == 0) return true;
			M->Shiva.T = Held;
			if (Left > 0) { if (--Left == 2) Walk->PendingStill = FString::Printf(TEXT("%s_k%d"), *N, K); return false; }
			if (++K > All) { M->PutShivaKnobs(0); return true; }
			M->PutShivaKnobs(K);
			Left = 12;
			return false;
		};
	}
	// QA setup, said in the walk's log: part of his health off at the start so a refill shows on the bar
	FAct Hurt(float Fraction)
	{
		return [Fraction](ALGGameMode*, ALGCharacter* A, float)
		{
			if (ULGHealthComponent* H = A->GetHealth()) { H->ApplyDamage(H->GetMaxHealth() * Fraction); Walk->Note(FString::Printf(TEXT("QA setup: health set to %.0f of %.0f, to show the cow's refill"), H->GetHealth(), H->GetMaxHealth())); }
			return true;
		};
	}
	// the comparison build: one of the murtis tried shown on the base
	FAct Show(const TCHAR* Name)
	{
		const FString N(Name);
		return [N](ALGGameMode* Mode, ALGCharacter*, float)
		{
			ULGMandir* M = const_cast<ULGMandir*>(Mode->FindMandir());
			Walk->Note(FString::Printf(TEXT("murti %s: %s"), *N, M && M->ShowSthanVariant(N) ? TEXT("shown") : TEXT("NOT IN THIS BUILD")));
			return true;
		};
	}
	FAct Record(bool bOn) { return [bOn](ALGGameMode*, ALGCharacter*, float) { Walk->bRecording = bOn && !Blind() && !StillsOnly(); Walk->Note(bOn ? TEXT("recording") : TEXT("recording stopped")); return true; }; }
	FAct Say(const TCHAR* Line)
	{
		const FString L(Line);
		return [L](ALGGameMode* Mode, ALGCharacter* A, float)
		{
			const ULGMandir* M = Mode->FindMandir();
			Walk->Note(FString::Printf(TEXT("%s | JS (%.2f, f %.2f) | stage %s, %d lit, act %d, doors %.2f, sheathed %d, laid %d, health %.0f"), *L, JsX(A), MP::FOf(JsZ(A)),
				M ? UTF8_TO_TCHAR(LGM::StageName(M->Scene.Stage)) : TEXT("-"), M ? M->Scene.LitCount() : -1, M ? static_cast<int32>(M->Scene.Act) : -1, M ? M->Scene.DoorsOpen() : -1.f,
				A->IsSheathed() ? 1 : 0, A->AreWeaponsLaid() ? 1 : 0, A->GetHealth() ? A->GetHealth()->GetHealth() : -1.f));
			return true;
		};
	}
	FAct Until(TFunction<bool(const ULGMandir*)> Pred, float Limit)
	{
		return [Pred, Limit](ALGGameMode* Mode, ALGCharacter*, float)
		{
			const ULGMandir* M = Mode->FindMandir();
			if (M && Pred(M)) return true;
			if (Walk->T > Limit) { Walk->Note(TEXT("TIMED OUT waiting: the run stops")); Walk->Abort(); return true; }
			return false;
		};
	}
	// Line said (with Say's state) only when Pred holds; else Otherwise, with the lens shown and the feed's state: a
	// line in the log is evidence only of what was so ("feeding her, on her own lens" said whatever the lens was)
	FAct SayWhen(TFunction<bool(const ULGMandir*)> Pred, const TCHAR* Line, const TCHAR* Otherwise)
	{
		const FAct Said = Say(Line);
		const FString OtherLine(Otherwise);
		return [Pred, Said, OtherLine](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			const ULGMandir* M = Mode->FindMandir();
			if (M && Pred(M)) return Said(Mode, A, Dt);
			Walk->Note(FString::Printf(TEXT("%s | lens %d, feeding %d"), *OtherLine, M ? static_cast<int32>(M->LensShown()) : -1, M && M->SthanCourt.bFeeding ? 1 : 0));
			return true;
		};
	}
	// the way out holds him. For Seconds he must stay on the road at the exit: within a metre of its line (f ExitF) and
	// no more than a metre back of the exit line (x ExitLineX). What was measured is logged ("exit hold: f=...
	// exitF=..."); a run that sees him put back stops ABORTED, and so does one whose stage is not Complete at the
	// hold's end
	FAct ExitHold(float Seconds)
	{
		return [Seconds](ALGGameMode* Mode, ALGCharacter* A, float)
		{
			const double HoldF = MP::FOf(JsZ(A)), HoldX = JsX(A);
			if (Walk->T == 0.f) { Walk->HoldLowF = Walk->HoldHighF = HoldF; Walk->HoldLowX = HoldX; }
			Walk->HoldLowF = FMath::Min(Walk->HoldLowF, HoldF);
			Walk->HoldHighF = FMath::Max(Walk->HoldHighF, HoldF);
			Walk->HoldLowX = FMath::Min(Walk->HoldLowX, HoldX);
			const bool bOffRoad = Walk->HoldLowF <= MP::ExitF - 1.0 || Walk->HoldHighF >= MP::ExitF + 1.0 || Walk->HoldLowX <= MP::ExitLineX - 1.0;
			if (Walk->T < Seconds && !bOffRoad) return false;
			const bool bComplete = Mode->GetStage() == ELGStage::Complete;
			Walk->Note(FString::Printf(TEXT("exit hold: f=%.2f (%.2f to %.2f) exitF=%.2f, x=%.2f (lowest %.2f) exit line x=%.2f, %.2f s after the way's end, stage %s"),
				HoldF, Walk->HoldLowF, Walk->HoldHighF, MP::ExitF, HoldX, Walk->HoldLowX, MP::ExitLineX, Walk->T, bComplete ? TEXT("Complete") : TEXT("NOT Complete")));
			if (bOffRoad)
			{
				Walk->Note(FString::Printf(TEXT("ABORTED: exit hold: he did not stay on the road at the exit (f %.2f to %.2f against exitF %.2f +- 1, x down to %.2f against the exit line %.2f - 1)"),
					Walk->HoldLowF, Walk->HoldHighF, MP::ExitF, Walk->HoldLowX, MP::ExitLineX));
				Walk->Abort();
			}
			else if (!bComplete)
			{
				Walk->Note(FString::Printf(TEXT("ABORTED: exit hold: stage NOT Complete %.2f s after the way's end (stage %d): the chapter did not go on"), Walk->T, static_cast<int32>(Mode->GetStage())));
				Walk->Abort();
			}
			return true;
		};
	}

	// with -devMandirOrbit, at each stop the view is turned a full circle twice, once as EYE turns
	// it (free look held) and once the thumb's way (the play camera, no free look), 60 degrees a second, then 15 degrees up and
	// back down, and every static mesh within 25 m that blinks out or back while it turns is noted by name, with the slowest
	// frame. "ORBIT POP" lines are what the player would see blink; any blink is an ORBIT FAIL
	struct FOrbitSeen { TArray<TWeakObjectPtr<UPrimitiveComponent>> Comps; TArray<bool> Hidden; TMap<FString, int32> Flips; float StartYaw = 0.f; float SlowestMs = 0.f; int32 NotLooking = 0; };
	bool OrbitOn() { return FParse::Param(LGLaunch::Line(), TEXT("devMandirOrbit")); }
	FAct Orbit(const TCHAR* Name, bool bEye = true)
	{
		const FString N(Name);
		return [N, bEye](ALGGameMode* Mode, ALGCharacter* A, float Dt)
		{
			if (!OrbitOn()) return true;
			static FOrbitSeen O;
			if (Walk->T == 0.f)
			{
				O = FOrbitSeen();
				O.StartYaw = Walk->Yaw;
				for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
				{
					UStaticMeshComponent* C = *It;
					if (!C || C->GetWorld() != Mode->GetWorld() || !C->IsRegistered()) continue;
					if (FVector::DistSquared(C->Bounds.Origin, A->GetActorLocation()) > FMath::Square(2500.f + C->Bounds.SphereRadius)) continue;
					O.Comps.Add(C);
					O.Hidden.Add(C->bHiddenInGame);
				}
				if (bEye) A->BeginFreeLook();
				Walk->Note(FString::Printf(TEXT("orbit %s: %d meshes within 25 m watched"), *N, O.Comps.Num()));
			}
			// asked again every frame until it takes
			if (bEye && !A->IsFreeLooking()) { A->BeginFreeLook(); ++O.NotLooking; }
			O.SlowestMs = FMath::Max(O.SlowestMs, static_cast<float>(FApp::GetDeltaTime() * 1000.0));
			for (int32 I = 0; I < O.Comps.Num(); ++I)
			{
				const UPrimitiveComponent* C = O.Comps[I].Get();
				if (!C || C->bHiddenInGame == O.Hidden[I]) continue;
				O.Hidden[I] = C->bHiddenInGame;
				const FString Key = FString::Printf(TEXT("%s/%s"), *GetNameSafe(C->GetOwner()), *GetNameSafe(Cast<UStaticMeshComponent>(C)->GetStaticMesh()));
				++O.Flips.FindOrAdd(Key);
			}
			// (a circle in 6 s, then up and back in 1 s; the walk's own steer moves the control as EYE's drag does)
			const float T = Walk->T;
			const float Yaw = O.StartYaw + FMath::Min(T, 6.f) * 60.f;
			const float Pitch = T < 6.f ? -8.f : T < 6.5f ? -8.f + (T - 6.f) * 46.f : 15.f - (T - 6.5f) * 46.f;
			Walk->Yaw = Yaw; Walk->Pitch = Pitch;
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(Mode, 0)) PC->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
			if (T < 7.f) return false;
			if (bEye) A->EndFreeLook();
			int32 Pops = 0;
			FString List;
			for (const TPair<FString, int32>& F : O.Flips) { Pops += F.Value; List += FString::Printf(TEXT(" %s x%d;"), *F.Key, F.Value); }
			Walk->Note(FString::Printf(TEXT("orbit %s done: %d blinks (%d meshes), slowest frame %.1f ms, %d frames not free-looking%s%s%s"), *N, Pops, O.Flips.Num(), O.SlowestMs, O.NotLooking, Pops ? TEXT(" ORBIT POP:") : TEXT(""), *List, Pops ? TEXT(" ORBIT FAIL") : TEXT("")));
			return true;
		};
	}

	TArray<FAct> Script;

	bool UsePart()
	{
		FString Part;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPart="), Part);
		return Part == TEXT("use");
	}
	void BuildUseScript()
	{
		static TWeakObjectPtr<ALGChest> Chest;
		Script.Reset();
		Script.Add(Record(true));
		Script.Add([](ALGGameMode* Mode, ALGCharacter* A, float)
		{
			for (TActorIterator<ALGChest> It(Mode->GetWorld()); It; ++It)
				if (!It->IsOpened() && (!Chest.IsValid() || FVector::Dist(It->GetActorLocation(), A->GetActorLocation()) < FVector::Dist(Chest->GetActorLocation(), A->GetActorLocation()))) Chest = *It;
			if (!Chest.IsValid()) { Walk->Note(TEXT("no chest in this chapter")); return true; }
			// (with the touch layer a chest opens by itself within 2 m, Settings > Controls' auto-loot: off here, so the tap is what opens it)
			if (const ULGSaveSubsystem* Saves = Mode->GetGameInstance()->GetSubsystem<ULGSaveSubsystem>(); Saves && Saves->GetSettings()) Saves->GetSettings()->bAutoLoot = false;
			// (before its front, which faces its +X)
			const FVector To = Chest->GetActorLocation() + Chest->GetActorForwardVector() * 130.f;
			Mode->PlaceArinJs(To.Y / 100.0, -To.X / 100.0, Chest->GetActorRotation().Yaw + 180.f, false, To.Z / 100.0);
			Walk->Yaw = Chest->GetActorRotation().Yaw + 180.f;
			return true;
		});
		Script.Add([](ALGGameMode* Mode, ALGCharacter*, float Dt) { Steer(Mode, Walk->Yaw, -12.f, Dt); return Walk->T >= 0.8f; });
		Script.Add(Still(TEXT("use_01_chest")));
		Script.Add([Tap = TapAt(TEXT("the chest"), [](ALGGameMode*, ALGCharacter*) { return Chest.IsValid() && Chest->IsOpened(); })](ALGGameMode* Mode, ALGCharacter* A, float Dt) { return !Chest.IsValid() || Tap(Mode, A, Dt); });
		Script.Add(Wait(1.2f));
		Script.Add(Still(TEXT("use_02_chest_open")));
		Script.Add(Wait(0.3f));
		Script.Add([Go = WalkTo(0.0, MP::FOf(16.0), false, 2.2), Tap = TapAt(TEXT("Father"), [](ALGGameMode* Mode, ALGCharacter*) { return Mode->GetStage() == ELGStage::Attack; }), bThere = false, bOn = false](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			if (Walk->T == 0.f && !bThere)
			{
				bOn = Mode->GetStage() == ELGStage::Arrival;
				if (bOn) { Mode->PlaceArinJs(0.0, 21.0, 0.f, true); Walk->Yaw = 0.f; }
			}
			if (!bOn) return true;
			if (!bThere) { bThere = Go(Mode, A, Dt); if (bThere) Walk->T = 0.f; return false; }
			return Tap(Mode, A, Dt);
		});
		Script.Add([Go = WalkTo(-10.3, MP::FOf(-298.8), false, 2.4), Tap = TapAt(TEXT("the hut's door"), [](ALGGameMode* Mode, ALGCharacter*) { return Mode->GetDirector()->GetBeatId() != TEXT("huts"); }), bThere = false, bOn = false](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			if (Walk->T == 0.f && !bThere) bOn = Mode->GetDirector() && Mode->GetDirector()->GetBeatId() == TEXT("huts");
			if (!bOn) return true;
			if (!bThere) { bThere = Go(Mode, A, Dt); if (bThere) Walk->T = 0.f; return false; }
			return Tap(Mode, A, Dt);
		});
		Script.Add(Still(TEXT("use_03_after")));
		Script.Add(Wait(0.8f));
		Script.Add(Record(false));
	}

	// -devMandirWalkPart=buttons (with -devTouch -devMandirWalkThumb): the phone's buttons round Mahadev's court. Of them only USE and
	// pause stand from his step onto the forecourt to the black (LGCore::Shiva::TouchShows; the court's own watch reads the discs in
	// every frame, TestShiva): here what a thumb held as its button went is let go, and all are back on every way out, in that frame:
	// back down the lane, a death, the checkpoint opened again, the skipped bow and the road on
	bool ButtonsPart()
	{
		FString Part;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPart="), Part);
		return Part == TEXT("buttons");
	}
	double LaneX() { return (LGCore::Shiva::Plan::LaneX0 + LGCore::Shiva::Plan::LaneX1) / 2.0; }
	// the evening as his save has it after Vishnu's hall, he on the lane at F
	FAct ToLane(double F)
	{
		return [F](ALGGameMode* Mode, ALGCharacter*, float)
		{
			ULGMandir* M = const_cast<ULGMandir*>(Mode->FindMandir());
			if (!M) return true;
			LGM::FSaved Saved;
			Saved.Stage = static_cast<uint8_t>(LGM::EStage::BladesTaken);
			Saved.Lamps = LGM::AllLamps;
			Saved.bRewards = true;
			if (Walk->T == 0.f) { M->BeginAltar(Saved, false); Mode->PlaceArinJs(LaneX(), MP::ZOf(F), 0.f, true); Walk->Yaw = 0.f; }
			return Walk->T >= 1.2f && M->HasShiva();
		};
	}
	// up the lane and over the line with thumbs down on buttons that go away there, put down Before metres short of it (bStick: a thumb on
	// the stick walks him). From the frame after, none of what they held is left and the stick's thumb still walks him; they lift
	// a second and more later and nothing answers
	FAct OverTheLine(TArray<FName> Simple, TArray<FName> Classic, double Before, bool bStick)
	{
		struct FOver { int32 At = 0; float DownAt = 0.f, CutAt = 0.f, LiftAt = 0.f; TArray<FVector2D> Spots; TArray<FName> Names; FString Was, Left; int32 Counts = 0; bool bSet = false, bWalked = true, bBlow = false; };
		return [Simple, Classic, Before, bStick, H = FOver()](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			const ULGTouchWidget* W = ThumbLayer(A);
			if (!W) return true;
			const float T = Walk->T;
			const double Cut = LGCore::Shiva::Plan::ForeInF, F = MP::FOf(JsZ(A));
			const auto Held = [A]() { FString L; for (const FName& N : A->GetActionsHeld()) if (N != TEXT("IA_Walk") && N != TEXT("IA_Sprint")) L += N.ToString() + TEXT(" "); return L + (A->IsGuarding() ? TEXT("guard ") : TEXT("")) + (A->IsFreeLookHeld() ? TEXT("free look ") : TEXT("")); };
			const auto Did = [A]() { int32 N = 0; for (const TPair<FString, int32>& C : A->GetActionCounts()) if (C.Key != TEXT("stop") && C.Key != TEXT("turn")) N += C.Value; return N; };
			const FVector2D Rest = W->StickRestCentre();
			if (H.At == 0)
			{
				Steer(Mode, 0.f, -8.f, Dt);
				if (bStick && T == 0.f) Finger(A, 0, 5u, Rest);
				if (bStick) Finger(A, 1, 5u, Rest - FVector2D(0.f, W->StickRadius())); else A->BotMove(FVector2D(0.f, 1.f));
				if (F < Cut - Before && T < 12.f) return false;
				H.Names = W->IsSimpleLayout() ? Simple : Classic;
				for (int32 I = 0; I < H.Names.Num(); ++I)
				{
					H.Spots.Add(W->ControlCentre(W->FindControl(H.Names[I])));
					Finger(A, 0, 7u + I, H.Spots[I]);
				}
				H.DownAt = T; H.At = 1;
				return false;
			}
			const bool bAway = !ULGMandir::TouchShows(A->GetWorld(), H.Names[0]);
			if (H.At == 1)
			{
				if (!bAway)
				{
					H.Was = Held();
					// (a wound-up blow stands him still: he is set over the line)
					if (T > H.DownAt + 2.f && !H.bSet) { H.bSet = true; Mode->PlaceArinJs(LaneX(), MP::ZOf(Cut + 0.2), 0.f, true); }
					return T > H.DownAt + 6.f;
				}
				H.CutAt = T; H.At = 2;
				return false;
			}
			if (H.At == 2)
			{
				// (the frame after the cut: the layer has drawn once without them)
				H.Left = Held();
				H.bWalked = !bStick || A->GetMoveInput().Size() > 0.5;
				H.bBlow = Before < 1.0 && A->GetCombo()->IsAttacking();
				H.At = 3;
				return false;
			}
			if (H.At == 3)
			{
				H.bWalked = H.bWalked && (!bStick || A->GetMoveInput().Size() > 0.5);
				H.bBlow = H.bBlow || (Before < 1.0 && A->GetCombo()->IsAttacking());
				if (!Held().IsEmpty() && H.Left.IsEmpty()) H.Left = Held() + TEXT("(later) ");
				if (T < H.CutAt + 1.8f) return false;
				H.Counts = Did();
				for (int32 I = 0; I < H.Names.Num(); ++I) Finger(A, 2, 7u + I, H.Spots[I]);
				H.LiftAt = T; H.At = 4;
				return false;
			}
			H.bBlow = H.bBlow || A->GetCombo()->IsAttacking();
			if (T < H.LiftAt + 0.7f) return false;
			if (bStick) Finger(A, 2, 5u, Rest); else A->BotMove(FVector2D::ZeroVector);
			FString Names;
			for (const FName& N : H.Names) Names += N.ToString() + TEXT(" ");
			const bool bOk = H.Left.IsEmpty() && H.bWalked && !H.bBlow && Did() == H.Counts;
			Walk->Note(FString::Printf(TEXT("THUMB %s: over the line with thumbs on %s%s, %s: %.2f s down before the cut%s, holding <%s>; the frame after it <%s>%s; lifted 1.8 s later: %s"), bOk ? TEXT("ok") : TEXT("FAIL"), *Names, bStick ? TEXT("and the stick") : TEXT(""),
				W->IsSimpleLayout() ? TEXT("Simple") : TEXT("Classic"), H.CutAt - H.DownAt, H.bSet ? TEXT(" (set over it)") : TEXT(""), *H.Was.TrimEnd(), *H.Left.TrimEnd(), !bStick ? TEXT("") : H.bWalked ? TEXT(", the stick's thumb walked him on") : TEXT(", THE STICK LET GO"),
				H.bBlow ? TEXT("A BLOW") : Did() == H.Counts ? TEXT("nothing answered") : TEXT("SOMETHING ANSWERED")));
			return true;
		};
	}
	// a way out of the court: Go begins it, and in the frame Out says he is out every button has its place again, drawn by the next
	FAct WayOut(const TCHAR* Name, FAct Go, TFunction<bool(ALGGameMode*, ALGCharacter*)> Out)
	{
		struct FOut { bool bGone = false, bBefore = false, bBack = false; float At = -1.f; };
		return [N = FString(Name), Go, Out, H = FOut()](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			const ULGTouchWidget* W = ThumbLayer(A);
			if (!W) return true;
			const TCHAR* const All[] = { TEXT("Attack"), TEXT("Dodge"), TEXT("Fire"), TEXT("Fury"), TEXT("Jump"), TEXT("Pull"), TEXT("Look"), TEXT("Weapon"), TEXT("IA_Light"), TEXT("IA_Heavy"), TEXT("IA_Roll"), TEXT("IA_Pull"), TEXT("IA_Surge"), TEXT("IA_Jump"), TEXT("IA_Pause") };
			bool bAll = true;
			for (const TCHAR* B : All) bAll = bAll && ULGMandir::TouchShows(A->GetWorld(), B);
			if (Walk->T == 0.f) H.bBefore = !bAll;
			if (!H.bGone) H.bGone = Go(Mode, A, Dt);
			if (H.At < 0.f)
			{
				// (Go may have moved him just now: asked again)
				if (!Out(Mode, A)) { if (Walk->T < 20.f) return false; Walk->Note(FString::Printf(TEXT("THUMB FAIL: %s: never out"), *N)); return true; }
				H.bBack = true;
				for (const TCHAR* B : All) H.bBack = H.bBack && ULGMandir::TouchShows(A->GetWorld(), B);
				H.At = Walk->T;
				return false;
			}
			const int32 I = W->FindControl(W->IsSimpleLayout() ? FName(TEXT("Attack")) : FName(TEXT("IA_Light")));
			const bool bDrawn = W->GetControls().IsValidIndex(I) && W->GetControls()[I].Fill && W->GetControls()[I].Fill->GetVisibility() != ESlateVisibility::Collapsed;
			Walk->Note(FString::Printf(TEXT("THUMB %s: %s, %s: USE and pause alone before it %s; out %.2f s on at JS (%.2f, f %.2f), every button back in that frame %s, ATTACK drawn by the next %s"), H.bBefore && H.bBack && bDrawn ? TEXT("ok") : TEXT("FAIL"), *N,
				W->IsSimpleLayout() ? TEXT("Simple") : TEXT("Classic"), H.bBefore ? TEXT("yes") : TEXT("NO"), H.At, JsX(A), MP::FOf(JsZ(A)), H.bBack ? TEXT("yes") : TEXT("NO"), bDrawn ? TEXT("yes") : TEXT("NO")));
			return true;
		};
	}
	void BuildButtonsScript()
	{
		namespace SP = LGCore::Shiva::Plan;
		const double Fore = SP::ForecourtF0 + 1.0;
		const auto AtShrine = [](ALGGameMode*, ALGCharacter* A) { return MP::FOf(JsZ(A)) < 5.0; };
		const auto IntoTheCourt = [&]()
		{
			Script.Add(WalkTo(SP::AxisX + 1.2, Fore, false, 0.4));
			Script.Add(WalkTo(SP::AxisX, Fore, true, 0.25));
			Script.Add(WalkTo(SP::AxisX, SP::CourtF0 + 2.5, true, 0.3));
		};
		Script.Reset();
		Script.Add(Record(true));
		Script.Add(ToLane(34.0));
		Script.Add(Still(TEXT("buttons_01_lane")));
		// an undecided blow and EYE under a walking thumb; then on foot back down the lane
		Script.Add(OverTheLine({ TEXT("Attack"), TEXT("Look") }, { TEXT("IA_Light"), TEXT("IA_Heavy") }, 0.5, true));
		Script.Add(Still(TEXT("buttons_02_forecourt")));
		Script.Add(WayOut(TEXT("back down the lane on foot"), WalkTo(LaneX(), SP::ForeOutF - 2.0, false, 0.3), [](ALGGameMode*, ALGCharacter* A) { return MP::FOf(JsZ(A)) < LGCore::Shiva::Plan::ForeOutF; }));
		Script.Add(WalkTo(LaneX(), 35.0, false, 0.3));
		// DODGE held (the block up); then a death in the court
		Script.Add(OverTheLine({ TEXT("Dodge") }, { TEXT("IA_Roll") }, 2.5, false));
		IntoTheCourt();
		Script.Add(WayOut(TEXT("a death in the court"), [](ALGGameMode*, ALGCharacter* A, float) { A->DefeatForQA(); return true; }, AtShrine));
		Script.Add(Wait(2.0f));
		// ATTACK held (the heavy blow wound up); then the checkpoint opened again from the forecourt
		Script.Add(ToLane(36.0));
		Script.Add(OverTheLine({ TEXT("Attack") }, { TEXT("IA_Heavy") }, 1.5, false));
		Script.Add(WalkTo(SP::AxisX + 1.2, Fore, false, 0.4));
		Script.Add(WayOut(TEXT("the checkpoint opened again"), [](ALGGameMode* Mode, ALGCharacter*, float) { Mode->OpenCheckpoint(TEXT("altar")); return true; }, AtShrine));
		Script.Add(Wait(1.0f));
		// the bow by the thumb, the skip in the skip's corner, the road on
		Script.Add(ToLane(39.0));
		Script.Add(WalkTo(LaneX(), Fore, false, 0.3));
		IntoTheCourt();
		Script.Add(WalkTo(SP::AxisX, SP::BowF - 2.0, true, 0.15));
		Script.Add(Wait(0.3f));
		Script.Add(BowByThumb(TEXT("Mahadev's court"), SP::AxisX, SP::BowF, SP::HoldSeconds, [](const ULGMandir* M) { return M->Shiva.Holds(); }));
		Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Bow; }, 8.f));
		Script.Add(Wait(1.0f));
		// (skipped he stands in the lit court; out by the gate on his own feet the road goes on)
		Script.Add(WayOut(TEXT("the bow skipped, out by the gate, the road on"), [At = 0, Goes = WalkTo(SP::AxisX, SP::ForecourtF0 + 0.4, false, 0.25)](ALGGameMode* Mode, ALGCharacter* A, float Dt) mutable
		{
			const ULGTouchWidget* W = ThumbLayer(A);
			const FVector2D Size = W->GetLastGeometry().GetLocalSize(), Corner(Size.X - 200.f, Size.Y - 80.f);
			if (At == 0) { At = 1; Finger(A, 0, 9u, Corner); return false; }
			if (At == 1)
			{
				const ULGMandir* M = Mode->FindMandir();
				if (M && M->Shiva.Act < LGCore::Shiva::EAct::Stay && Walk->T < 3.f) return false;
				Walk->Note(FString::Printf(TEXT("the skip held %.2f s"), Walk->T));
				Finger(A, 2, 9u, Corner);
				Walk->Stuck = 0.f;
				Walk->LastAt = A->GetActorLocation();
				At = 2;
				return false;
			}
			return Goes(Mode, A, Dt);
		}, [](ALGGameMode* Mode, ALGCharacter*) { return Mode->GetStage() == ELGStage::Complete; }));
		Script.Add(Wait(2.0f));
		Script.Add(Record(false));
	}

	// -devMandirWalkPart=shiva: the same walk, recorded from the way out on (Mahadev's open court, lg.ShivaCourt)
	// -devMandirWalkPart=court: that way out alone, a minute of play: the hall's scene stands done, as a save from after it brings it
	// back, and he begins before the east gate (CourtFrom: the step it begins with)
	int32 CourtFrom = 0;
	bool CourtPart()
	{
		FString Part;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPart="), Part);
		return Part == TEXT("court");
	}
	bool ShivaPart()
	{
		FString Part;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPart="), Part);
		return Part == TEXT("shiva");
	}

	void BuildMandirScript()
	{
		Script.Reset();
		Script.Add(Record(!ShivaPart()));
		Script.Add(Say(TEXT("start at the shrine's checkpoint")));
		// the carved gate and its toran, all seven dark beyond it (from the checkpoint, 7 m back, looking up)
		Script.Add(Face(0.f, 9.f, 1.6f));
		Script.Add(Still(TEXT("01_gate")));
		Script.Add(Wait(0.3f));
		Script.Add(Face(0.f, -8.f, 0.6f));
		// the ember: the fire
		Script.Add(WalkTo(MP::StandAt.X, MP::FOf(MP::StandAt.Z), false));
		Script.Add(Face(0.f, -8.f, 0.4f));
		Script.Add(Tap());
		Script.Add(Wait(1.0f));
		Script.Add(Say(TEXT("took the fire")));
		Script.Add(Orbit(TEXT("ember")));
		Script.Add(Orbit(TEXT("ember-thumb"), false));
		// in through the gate (up the steps and round the ember's stand, which stands on the axis)
		Script.Add(WalkTo(1.1, -1.2, true, 0.35));
		Script.Add(WalkTo(1.1, 0.7, true, 0.35));
		Script.Add(WalkTo(0.0, 1.6, true));
		Script.Add(Face(0.f, -6.f, 0.6f));
		// the seven lamps (the pillar's side toward the axis)
		const struct { int I; double X, F; } Stops[] = {
			{ LGM::Lamp::L1, -5.7, 5.5 }, { LGM::Lamp::R1, 5.7, 5.5 }, { LGM::Lamp::R2, 4.7, 12.5 }, { LGM::Lamp::L2, -4.7, 12.5 },
			{ LGM::Lamp::L3, -3.2, 19.5 }, { LGM::Lamp::R3, 3.2, 19.5 }, { LGM::Lamp::C7, 0.0, 21.4 } };
		for (const auto& S : Stops)
		{
			Script.Add(WalkTo(S.X, S.F, false, 0.35));
			Script.Add(Wait(0.15f));
			Script.Add(Tap());
			Script.Add(Wait(1.1f));
			Script.Add(Say(*FString::Printf(TEXT("lamp %d"), S.I)));
		}
		// round the tulsi with the fire, its eight diyas catching (no button), through the second bell line on the
		// run on the way down
		const double Tx = MP::TulsiAt.X, Tf = MP::FOf(MP::TulsiAt.Z), Lp = MP::TulsiSide / 2.0 + 0.46;
		Script.Add(WalkTo(Tx - Lp, Tf + Lp, false, 0.3));
		Script.Add(WalkTo(Tx + Lp, Tf + Lp, false, 0.3));
		Script.Add(WalkTo(Tx + Lp, Tf - Lp, false, 0.3));
		Script.Add(WalkTo(Tx - Lp, Tf - Lp, false, 0.3));
		Script.Add(WalkTo(Tx - Lp, Tf + Lp, false, 0.3));
		Script.Add(FAct([](ALGGameMode* Mode, ALGCharacter*, float)
		{
			const ULGMandir* M = Mode->FindMandir();
			int32 N = 0;
			for (int32 I = 0; M && I < MP::NumTulsiDiyas; ++I) N += M->Yard.DiyaLit(I) ? 1 : 0;
			Walk->Note(FString::Printf(TEXT("round the tulsi: %d of its %d diyas lit"), N, MP::NumTulsiDiyas));
			return true;
		}));
		Script.Add(WalkTo(Tx - Lp, Tf - Lp, false, 0.3));
		// the courtyard lit, from its lower half looking up to the hall
		Script.Add(WalkTo(0.0, 7.0, false));
		Script.Add(Face(0.f, -4.f, 1.8f));
		Script.Add(Still(TEXT("02_courtyard_lit")));
		Script.Add(Orbit(TEXT("courtyard")));
		Script.Add(Orbit(TEXT("courtyard-thumb"), false));
		Script.Add(Wait(0.3f));
		// on the run through both bell lines, down across the first and back up across both, the fire still carried (play-1: lamp to lamp ran along the lines, and only two bells rang)
		Script.Add(WalkTo(-2.5, 3.6, false, 0.4));
		Script.Add(WalkTo(-2.5, 14.2, false, 0.4));
		Script.Add(Still(TEXT("02b_bell_lines")));
		Script.Add(FAct([](ALGGameMode* Mode, ALGCharacter*, float)
		{
			const ULGMandir* M = Mode->FindMandir();
			int32 N = 0;
			for (int32 I = 0; M && I < LGCore::Mandir::Court::ChimeCount(); ++I) N += M->Yard.Swing(I) > 0.f ? 1 : 0;
			Walk->Note(FString::Printf(TEXT("through the bell lines: %d bells swinging"), N));
			return true;
		}));
		// the bell, from the porch floor
		// (round the centre lamp, which stands on the axis at f 22.5)
		Script.Add(WalkTo(1.4, 21.4, false, 0.4));
		Script.Add(WalkTo(1.4, 23.6, false, 0.4));
		Script.Add(WalkTo(0.0, 24.6, false));
		Script.Add(WalkTo(0.0, 27.3, true, 0.12));
		Script.Add(Say(TEXT("on the porch")));
		Script.Add(Orbit(TEXT("bell")));
		Script.Add(Orbit(TEXT("bell-thumb"), false));
		FString PushAt;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPush="), PushAt);
		if (PushAt == TEXT("closed")) { Script.Add(Push(0.0, 31.0, 14.f, TEXT("closed doors"))); Script.Add(Say(TEXT("after the push"))); Script.Add(Record(false)); return; }
		Script.Add(Face(0.f, 4.f, 0.8f));
		Script.Add(Tap());
		Script.Add(Wait(0.45f));
		Script.Add(Still(TEXT("03_bell")));
		Script.Add(Wait(1.4f));
		Script.Add(Still(TEXT("04_doors_opening")));
		// (QA only, -devMandirWalkPorch: E pressed again while the doors open must not ring the bell again ("Mandir: tap, the
		// bell" once only in the game log, act 0 said here), and once they stand open E from the porch's front corner, where
		// the bell was in reach and the threshold's 1.5 m is not, lays the blades)
		const bool bPorch = FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkPorch"));
		if (bPorch)
		{
			Script.Add(Tap());
			Script.Add(Wait(0.1f));
			Script.Add(Say(TEXT("porch: E pressed while the doors open")));
		}
		Script.Add(Until([](const ULGMandir* M) { return M->Scene.DoorsFullyOpen(); }, 6.f));
		Script.Add(Say(TEXT("doors open")));
		Script.Add(Wait(0.6f));
		if (PushAt == TEXT("open")) { Script.Add(Push(0.0, 31.0, 14.f, TEXT("open doors, blades not laid"))); Script.Add(Say(TEXT("after the push"))); Script.Add(Record(false)); return; }
		if (bPorch)
		{
			// (1.5 m off the axis on the porch's front: 1.53 m from the bell, 2.12 m from the blades' place)
			Script.Add(WalkTo(1.5, 27.1, true, 0.12));
			Script.Add(Face(0.f, -6.f, 0.5f));
			Script.Add(Say(TEXT("porch: at the front corner, the doors open")));
		}
		else
		{
			// the blades at the threshold (past f 28.0, where the blades' place is nearer than the bell's)
			Script.Add(WalkTo(0.0, 28.3, true, 0.1));
			Script.Add(Face(0.f, -6.f, 0.5f));
		}
		Script.Add(Tap());
		Script.Add(Wait(1.9f));
		Script.Add(Still(TEXT("05_threshold_blades")));
		Script.Add(Orbit(TEXT("threshold")));
		Script.Add(Orbit(TEXT("threshold-thumb"), false));
		Script.Add(Until([](const ULGMandir* M) { return M->Scene.Stage == LGM::EStage::BladesLaid && M->Scene.Act == LGM::EAct::None; }, 4.f));
		Script.Add(Say(TEXT("blades laid")));
		Script.Add(Wait(0.8f));
		// (what he laid down from over his head, and on his way in between it)
		Script.Add(Face(0.f, -48.f, 0.7f));
		Script.Add(Still(TEXT("05b_laid")));
		Script.Add(WalkTo(0.0, 28.7, true, 0.12));
		Script.Add(Still(TEXT("05c_between")));
		// the bow
		Script.Add(WalkTo(0.0, MP::BowF, true, 0.2));
		Script.Add(Face(0.f, -8.f, 0.5f));
		Script.Append(Bow(TEXT("Vishnu's hall"), 0.0, MP::BowF, 0.0, MP::BowF - 1.8, MP::BowHoldSeconds, 2.3f, [](const ULGMandir* M) { return M->Scene.Act == LGM::EAct::BowSettle || M->Scene.Act == LGM::EAct::Voice; }));
		Script.Add(Say(TEXT("bowed")));
		Script.Add(Wait(4.0f));
		// (lens A1: the murti whole, his bowed back low in frame; an extra to the six)
		Script.Add(Still(TEXT("06b_bow_murti")));
		Script.Add(Until([](const ULGMandir* M) { return M->Scene.Act == LGM::EAct::Voice; }, 8.f));
		Script.Add(Say(TEXT("the voice line")));
		// (lens V: him kneeling, head bowed, the seven flames beyond the door)
		Script.Add(Wait(1.6f));
		Script.Add(Still(TEXT("06_bow")));
		Script.Add(Until([](const ULGMandir* M) { return M->Scene.Complete() && M->Scene.Act == LGM::EAct::None; }, 12.f));
		Script.Add(Say(TEXT("rewards")));
		Script.Add(Wait(1.2f));
		if (PushAt == TEXT("hall")) { Script.Add(Push(0.0, 37.5, 14.f, TEXT("the hall, toward the murti"))); Script.Add(Say(TEXT("after the push"))); Script.Add(Record(false)); return; }
		// out, the blades taken up (the film ends here: the walk out is played, not recorded)
		Script.Add(WalkTo(0.0, 29.9, true, 0.3));
		Script.Add(Face(180.f, -34.f, 0.9f));
		Script.Add(Still(TEXT("06c_before_them")));
		Script.Add(WalkTo(0.0, 27.2, true, 0.3));
		Script.Add(Say(TEXT("past the blades")));
		Script.Add(Until([](const ULGMandir* M) { return M->Scene.Stage == LGM::EStage::BladesTaken; }, 5.f));
		Script.Add(Wait(0.6f));
		// the way on, no cut: down the steps round the centre lamp, along the lit pairs to the east gate, out on the
		// walk past the exit line, where Chapter One goes on
		Script.Add(WalkTo(0.0, 24.6, false));
		Script.Add(WalkTo(1.4, 23.6, false, 0.4));
		Script.Add(WalkTo(MP::PathFrom.X, MP::FOf(MP::PathFrom.Z) - 3.0, false, 0.4));
		Script.Add(WalkTo(MP::PathTurn.X, MP::FOf(MP::PathTurn.Z), false, 0.4));
		Script.Add(Face(90.f, -6.f, 0.8f));
		if (ShivaPart()) Script.Add(Record(true));
		Script.Add(Still(TEXT("07_way_out")));
		CourtFrom = Script.Num();
		Script.Add(Until([](const ULGMandir* M) { return M->Yard.ExitPassable(); }, LGCore::Shiva::FComing::GateWaitMost + LGCore::Shiva::FComing::SettleMost + 3.f));   // (longer than the gate may wait for the court)
		Script.Add(WalkTo(MP::Court.X1 - 0.6, MP::ExitF, false, 0.4));
		Script.Add(Still(TEXT("08_east_gate")));
		// Mahadev's open court (lg.ShivaCourt): out on the walk, north up the lane of diyas beside the hall, west along the
		// forecourt behind it, in through the court's gate under its bells, up the court to the flags, the bow held, the
		// blades laid and the kneel, the rise to the face, back down at him, he stands; a look round the lit court, and out by
		// the gate; then the chapter goes on
		// (only when the court's level is in this build: with lg.ShivaCourtLevel pointed at a missing one the walk goes on out
		// past the exit line, the fallback's own test)
		const IConsoleVariable* CourtLevel = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.ShivaCourtLevel"));
		if (ULGMandir::ShivaOn() && CourtLevel && FPackageName::DoesPackageExist(CourtLevel->GetString()))
		{
			namespace SP = LGCore::Shiva::Plan;
			const double Lx = (SP::LaneX0 + SP::LaneX1) / 2.0;
			Script.Add(Until([](const ULGMandir* M) { return M->HasShiva(); }, 60.f));      // (on a crowded machine the level comes in slowly: 6 s of the walk were over before it was there)
			// (he comes here as from a scene. A quarter second after any scene the lens guard makes the scenery round him solid
			// once more, ULGCameraGuard::SolidifyProps, and with the court loaded one of its pieces held his feet 35 cm in the air:,
			// in every build since the court, and no walk that began at the shrine had shown it)
			Script.Add(FAct([](ALGGameMode* Mode, ALGCharacter*, float)
			{
				int32 All = 0;
				FString Court;
				for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
				{
					if (It->GetWorld() != Mode->GetWorld() || !LGSolid::SolidifyProp(*It)) continue;
					++All;
					if (const FString N = It->GetStaticMesh()->GetName(); N.StartsWith(TEXT("shiva_"))) Court += TEXT(" ") + N;
				}
				Walk->Note(FString::Printf(TEXT("as after a scene: %d props made solid, of the court:%s"), All, Court.IsEmpty() ? TEXT(" none") : *Court));
				if (!Court.IsEmpty()) { Walk->Note(TEXT("ABORTED: a piece of the court is solid beside the boxes its level has for it")); Walk->Abort(); }
				return true;
			}));
			Script.Add(WalkTo(Lx, MP::ExitF, false, 0.3));
			Script.Add(Face(0.f, -2.f, 0.8f));
			Script.Add(Still(TEXT("09_lane")));
			Script.Add(WalkTo(Lx, 33.0, false, 0.4));
			Script.Add(Still(TEXT("09_way")));
			Script.Add(Tries(TEXT("09_way")));
			Script.Add(WalkTo(Lx, SP::ForecourtF0 + 1.0, false, 0.3));
			Script.Add(WalkTo(SP::AxisX + 6.0, SP::ForecourtF0 + 1.0, false, 0.4));
			Script.Add(Still(TEXT("10_a_forecourt")));
			Script.Add(WalkTo(SP::AxisX + 1.2, SP::ForecourtF0 + 1.0, false, 0.4));
			Script.Add(WalkTo(SP::AxisX, SP::ForecourtF0 + 1.0, true, 0.25));
			Script.Add(Face(0.f, 6.f, 1.0f));
			Script.Add(Still(TEXT("10_court_gate")));
			Script.Add(Tries(TEXT("10_court_gate")));
			Script.Add(WalkTo(SP::AxisX, SP::CourtF0 + 2.5, true, 0.3));
			Script.Add(Face(0.f, 8.f, 0.8f));
			Script.Add(Still(TEXT("11_court")));
			Script.Add(Tries(TEXT("11_court")));
			Script.Add(WalkTo(SP::AxisX, SP::BowF, true, 0.2));
			Script.Add(Face(0.f, 6.f, 0.6f));
			Script.Add(Still(TEXT("12_flags")));
			Script.Append(Bow(TEXT("Mahadev's court"), SP::AxisX, SP::BowF, SP::AxisX, SP::BowF - 2.0, SP::HoldSeconds, SP::HoldSeconds + 0.3f, [](const ULGMandir* M) { return M->Shiva.Holds(); }));
			Script.Add(Say(TEXT("bowed before Mahadev")));
			Script.Add(Wait(1.8f));
			Script.Add(Still(TEXT("13_kneel")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Laying && M->Shiva.T >= SP::BladesShotAt + 0.4f; }, 6.f));
			Script.Add(Still(TEXT("13_blades")));
			// (the far wide with every lamp burning, just before the lens leaves it)
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Bow && M->Shiva.T >= SP::BowSeconds - 0.6f; }, 12.f));
			Script.Add(Still(TEXT("14_wide")));
			Script.Add(Tries(TEXT("14_wide")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Crane; }, 8.f));
			Script.Add(Wait(2.0f));
			Script.Add(Still(TEXT("14_crane")));
			Script.Add(Tries(TEXT("14_crane")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Face; }, 12.f));
			Script.Add(Wait(0.8f));
			Script.Add(Still(TEXT("15_face")));
			Script.Add(Tries(TEXT("15_face")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Beside; }, 8.f));
			Script.Add(Wait(1.2f));
			Script.Add(Still(TEXT("16_beside")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Rise; }, 8.f));
			Script.Add(Wait(1.5f));
			Script.Add(Still(TEXT("17_stands")));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.Act == LGCore::Shiva::EAct::Stay; }, 8.f));
			Script.Add(Say(TEXT("the lit court is his")));
			Script.Add(Wait(1.2f));
			Script.Add(Still(TEXT("18_lit_court")));
			Script.Add(Tries(TEXT("18_lit_court")));
			if (OffscreenProbe())
			{
				Script.Add(Frames(TEXT("lg.OffscreenAhead 2"), 10));
				Script.Add(Frames(TEXT("r.ScreenPercentage 400"), 16));
				Script.Add(Frames(TEXT("lg.OffscreenAhead 10"), 26));
				Script.Add(Frames(TEXT("lg.OffscreenAhead 20"), 36));
				Script.Add(Frames(TEXT("lg.OffscreenAhead 2"), 16));
				Script.Add(Frames(TEXT("r.ScreenPercentage 100"), 10));
			}
			Script.Add(WalkTo(SP::AxisX + 1.9, SP::BowF - 1.0, true, 0.3));
			Script.Add(Face(100.f, -2.f, 1.6f));
			Script.Add(Still(TEXT("18_nandi")));
			Script.Add(WalkTo(SP::AxisX + 0.2, SP::OutF - 0.6, true, 0.3));
			Script.Add(WalkTo(SP::AxisX, SP::CourtF0 + 1.6, false, 0.3));
			Script.Add(Still(TEXT("19_out")));
			Script.Add(WalkTo(SP::AxisX, SP::ForecourtF0 + 0.4, false, 0.25));
			Script.Add(Until([](const ULGMandir* M) { return M->Shiva.bDone; }, 8.f));
			Script.Add(Wait(SP::EndFadeSeconds + 0.5f));   // (the fade to black, then Complete begins)
			Script.Add(FAct([](ALGGameMode* Mode, ALGCharacter* A, float)
			{
				Walk->Note(FString::Printf(TEXT("Mahadev's court done at x %.2f f %.2f, stage %s"), JsX(A), MP::FOf(JsZ(A)), Mode->GetStage() == ELGStage::Complete ? TEXT("Complete") : TEXT("NOT Complete")));
				if (Mode->GetStage() != ELGStage::Complete) { Walk->Note(TEXT("ABORTED: the chapter did not go on after Mahadev's court")); Walk->Abort(); }
				return true;
			}));
			Script.Add(Wait(3.0f));
			Script.Add(Record(false));
			return;
		}
		// (out past the exit line: the walk ends the moment the courtyard has him out; Complete begins there, and the ending's
		// film takes the lens)
		Script.Add(WalkTo(MP::ExitLineX + 0.7, MP::ExitF, false, 0.3, [](const ULGMandir* M) { return M->Yard.bExitReached; }));
		Script.Add(Until([](const ULGMandir* M) { return M->Yard.bExitReached; }, 6.f));
		// (and he stays there a second into Complete: the evidence the way's end did not hide a clamp putting him back)
		Script.Add(ExitHold(1.0f));
		Script.Add(Say(TEXT("out past the exit line: Chapter One goes on")));
		Script.Add(Wait(3.0f));
		Script.Add(Record(false));
		// (pass 2's corner walk, -devMandirWalkCorners: each courtyard corner walked into, then the ember)
		if (!FParse::Param(LGLaunch::Line(), TEXT("devMandirWalkCorners"))) return;
		Script.Add(WalkTo(0.0, 24.6, false));
		Script.Add(WalkTo(1.4, 23.6, false, 0.4));
		Script.Add(WalkTo(1.4, 21.4, false, 0.4));
		// the courtyard's four corners, walked into (a STUCK line here is a collision fault): back right, front
		// right, front left, back left, then down the left side and back to the axis
		Script.Add(WalkTo(7.8, 21.0, false, 0.4));
		Script.Add(Probe(9.0, 29.4, TEXT("back right")));
		Script.Add(WalkTo(7.8, 21.0, false, 0.4));
		Script.Add(WalkTo(7.8, 4.0, false, 0.4));
		Script.Add(Probe(9.0, 1.8, TEXT("front right")));
		Script.Add(WalkTo(0.0, 3.0, false, 0.4));
		Script.Add(WalkTo(-7.8, 4.0, false, 0.4));
		Script.Add(Probe(-9.0, 1.8, TEXT("front left")));
		Script.Add(WalkTo(-7.8, 4.0, false, 0.4));
		Script.Add(WalkTo(-7.8, 21.0, false, 0.4));
		Script.Add(Probe(-9.0, 29.4, TEXT("back left")));
		Script.Add(WalkTo(-7.8, 21.0, false, 0.4));
		Script.Add(WalkTo(-7.8, 16.0, false, 0.4));
		Script.Add(WalkTo(0.0, 12.0, false));
		Script.Add(WalkTo(0.0, 1.4, false));
		Script.Add(WalkTo(1.1, 0.7, true, 0.35));
		Script.Add(WalkTo(1.1, -1.0, true, 0.35));
		Script.Add(Face(180.f, -8.f, 0.6f));
		Script.Add(Say(TEXT("at the ember")));
		Script.Add(Tap());
		Script.Add(Wait(3.0f));
		Script.Add(Say(TEXT("the chapter's end")));
	}

	// the sthan's court as played from the gate's checkpoint: in from the lane under the bell, the bell rung, the
	// cow fed at her head (a third of his health off first, so her refill shows), the bow before Mahadev from the bow
	// spot, then out of the court and on down the lane toward the mountain gate
	void BuildSthanScript()
	{
		Script.Reset();
		Script.Add(Say(TEXT("start at the gate's checkpoint")));
		Script.Add(Hurt(0.3f));
		Script.Add(Wait(1.0f));
		Script.Add(Record(true));
		const double Lane = MP::SthanCourt.X0 - 1.6, Axis = MP::FOf(MP::SthanBowAt.Z);
		Script.Add(WalkTo(Lane, Axis, false));
		Script.Add(Face(90.f, -6.f, 1.0f));
		Script.Add(Still(TEXT("sthan_01_approach")));
		// on the threshold, the bell just ahead in reach: E rings it (from the court's side he turned back to it and faced
		// the lens: play-1)
		Script.Add(WalkTo(MP::SthanBellAt.X - 0.55, Axis, true, 0.2));
		Script.Add(Face(90.f, 2.f, 0.5f));
		Script.Add(Tap());
		Script.Add(Wait(1.0f));
		Script.Add(Still(TEXT("sthan_02_bell")));
		Script.Add(Until([](const ULGMandir* M) { return M->SthanCourt.bRung; }, 4.f));
		Script.Add(Say(TEXT("the sthan's bell rung")));
		Script.Add(Wait(0.6f));
		// across her trough from her, facing her face (yaw about 112): E feeds her. (play-2: fed from her side by the
		// bell's post, the turn to the bow swung the camera's arm through the post into his head, and her body filled the
		// frame behind him; from here the bow spot is 67 degrees round and his way to it passes a metre clear of her.) In by
		// a point off the post. While she eats the feed's own lens (ELens::Feed, after play-3, whose still from behind
		// him showed the lane wall and the log house and not her): from here, west of FeedLensSplitX, the front lens at
		// (8.2, -3.0) 2.1 m over the paving and 1.5 m off the south wall, 4.55 m from him, aimed at the middle of him and
		// her head and withers: him three-quarter (73 degrees off his face) right of centre, her head just left of it, her
		// whole body in 16:9 (her head and withers in 9:16, her tail out). Eased in over FeedLensBlendSeconds: the still at
		// 1.4 s is on it
		const double FeedX = MP::CowHeadAt.X - 1.0, FeedZ = MP::CowHeadAt.Z - 0.4;
		Script.Add(WalkTo(MP::SthanBellAt.X + 0.8, MP::FOf(-1.0), true, 0.3));
		Script.Add(WalkTo(FeedX, MP::FOf(FeedZ), true, 0.15));
		Script.Add(Face(FMath::RadiansToDegrees(FMath::Atan2(MP::CowHeadAt.X - FeedX, -(MP::CowHeadAt.Z - FeedZ))), -10.f, 0.8f));
		Script.Add(Tap());
		Script.Add(Wait(1.4f));
		Script.Add(SayWhen([](const ULGMandir* M) { return M->SthanCourt.bFeeding && M->LensShown() == LGM::ELens::Feed; }, TEXT("feeding her, on her own lens"),
			TEXT("NOT ON HER OWN LENS 1.4 s after the tap")));
		Script.Add(Still(TEXT("sthan_03_cow")));
		Script.Add(Until([](const ULGMandir* M) { return !M->SthanCourt.bFeeding; }, 6.f));
		Script.Add(Say(TEXT("fed the cow")));
		Script.Add(Wait(0.8f));
		// the bow, held
		Script.Add(WalkTo(MP::SthanBowAt.X, Axis, true, 0.25));
		Script.Add(Face(90.f, -6.f, 1.0f));
		Script.Add(Still(TEXT("sthan_04_before_bow")));
		Script.Append(Bow(TEXT("the sthan"), MP::SthanBowAt.X, Axis, MP::SthanBowAt.X, MP::FOf(MP::SthanBowAt.Z - 1.8), MP::SthanHoldSeconds, 2.3f, [](const ULGMandir* M) { return M->Sthan.Holds(); }));
		Script.Add(Wait(3.0f));
		Script.Add(Still(TEXT("sthan_05_bow")));
		Script.Add(Until([](const ULGMandir* M) { return M->Sthan.bDone && !M->Sthan.Holds(); }, 8.f));
		Script.Add(Say(TEXT("bowed, rewards")));
		Script.Add(Wait(1.2f));
		// out through the opening and on down the lane to the mountain gate
		Script.Add(WalkTo(Lane + 0.4, Axis, false, 0.4));
		Script.Add(WalkTo(1.2, MP::FOf(-3.6), false, 0.4));
		Script.Add(Face(-40.f, -6.f, 1.0f));
		Script.Add(Say(TEXT("on the lane to the mountain gate")));
		Script.Add(Wait(1.5f));
		Script.Add(Record(false));
	}

	// the comparison: each murti tried shown in turn on the base, seen from the lane's approach and from the bow spot, the
	// same light and lens for each (no recording)
	void BuildSthanCompareScript()
	{
		static const TCHAR* Names[] = { TEXT("lingam"), TEXT("standing"), TEXT("nataraja"), TEXT("somaskanda") };
		Script.Reset();
		Script.Add(Say(TEXT("the murtis side by side")));
		const double Axis = MP::FOf(MP::SthanBowAt.Z);
		// the lens a little left of the murti's line (yaw 90): the murti and the Nandi stand clear right of his shoulder,
		// not behind his head (court-2: square on, his head covered the base)
		constexpr float CmpYaw = 66.f;
		Script.Add(WalkTo(MP::SthanCourt.X0 - 1.6, Axis, true, 0.2));
		Script.Add(Face(CmpYaw, -4.f, 1.5f));
		for (const TCHAR* N : Names)
		{
			Script.Add(Show(N));
			Script.Add(Wait(0.5f));
			Script.Add(Still(*FString::Printf(TEXT("cmp_%s_approach"), N)));
			Script.Add(Wait(0.2f));
		}
		Script.Add(WalkTo(MP::SthanBowAt.X, Axis, true, 0.2));
		Script.Add(Face(CmpYaw, -4.f, 1.5f));
		for (const TCHAR* N : Names)
		{
			Script.Add(Show(N));
			Script.Add(Wait(0.5f));
			Script.Add(Still(*FString::Printf(TEXT("cmp_%s_bow"), N)));
			Script.Add(Wait(0.2f));
		}
	}
}

bool LGMandirWalk::Active()
{
	static const bool bOn = [] { FString D; return FParse::Value(LGLaunch::Line(), TEXT("devMandirWalk="), D) && !D.IsEmpty(); }();
	return bOn;
}

void LGMandirWalk::Tick(ALGGameMode* Mode, float Dt)
{
	if (!Active() || !Mode) return;
	ALGCharacter* A = WalkArin(Mode);
	if (!A) return;
	if (!Walk)
	{
		Walk = new FWalk();
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalk="), Walk->Dir);
		FString Part;
		FParse::Value(LGLaunch::Line(), TEXT("devMandirWalkPart="), Part);
		Walk->bSthan = Part.StartsWith(TEXT("sthan"));
		IFileManager::Get().MakeDirectory(*FPaths::Combine(Walk->Dir, TEXT("frames")), true);
		if (Part == TEXT("sthan_cmp")) BuildSthanCompareScript();
		else if (UsePart()) BuildUseScript();
		else if (ButtonsPart()) BuildButtonsScript();
		else if (Walk->bSthan) BuildSthanScript();
		else BuildMandirScript();
		if (CourtPart())
		{
			Script.RemoveAt(0, CourtFrom);
			Script.Insert(FAct([](ALGGameMode* M, ALGCharacter*, float)
			{
				LGM::FSaved Done;
				Done.Stage = static_cast<uint8>(LGM::EStage::BladesTaken);
				Done.Lamps = LGM::AllLamps;
				Done.bRewards = true;
				if (ULGMandir* Hall = const_cast<ULGMandir*>(M->FindMandir())) Hall->BeginAltar(Done, false, false);
				M->PlaceArinJs(MP::Court.X1 - 2.0, MP::ZOf(MP::ExitF), 90.0, true);
				Walk->Note(TEXT("QA setup: the hall's scene stands done, he begins before the east gate"));
				return true;
			}), 0);
			Script.Insert(Record(true), 1);
		}
		Walk->Shot = UGameViewportClient::OnScreenshotCaptured().AddStatic(&OnShot);
		Walk->Yaw = A->GetActorRotation().Yaw;
		if (!Walk->bSthan && !UsePart() && !ButtonsPart() && !A->HasHammer()) A->GrantHammer(false);
	}
	if (Walk->bQuit) return;
	// the loading gate down, and two seconds for the view to settle
	const APlayerController* PC = UGameplayStatics::GetPlayerController(Mode, 0);
	const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
	if (!Walk->bStarted)
	{
		if ((Hud && Hud->IsLoadingGateUp()) || (Walk->Clock += Dt) < 2.f) return;
		Walk->bStarted = true;
		Walk->Clock = 0.f;
		Walk->Note(FString::Printf(TEXT("begins (%s), %d steps"), UsePart() ? TEXT("USE's taps") : Walk->bSthan ? TEXT("the sthan") : TEXT("the mandir"), Script.Num()));
	}
	Walk->Clock += Dt;
	if (Walk->Step < Script.Num())
	{
		if (Script[Walk->Step](Mode, A, Dt)) { ++Walk->Step; Walk->T = 0.f; }
		else Walk->T += Dt;
	}
	// every frame from the player's view (the HUD's canvas with it), while recording or a still is due
	if (Walk->bRecording || !Walk->PendingStill.IsEmpty()) FScreenshotRequest::RequestScreenshot(FPaths::Combine(Walk->Dir, TEXT("unused.png")), true, false);
	if (Walk->Step >= Script.Num() && Walk->PendingStill.IsEmpty() && !Walk->bRecording)
	{
		Walk->bQuit = true;
		Walk->Note(FString::Printf(TEXT("%s: %d frames"), Walk->bAborted ? TEXT("stopped early") : TEXT("done"), Walk->Frame));
		FFileHelper::SaveStringToFile(Walk->Log, *FPaths::Combine(Walk->Dir, TEXT("walk.log")));
		UGameViewportClient::OnScreenshotCaptured().Remove(Walk->Shot);
		FPlatformMisc::RequestExit(false);
	}
	// (a safety stop: never longer than four minutes of play)
	if (Walk->Clock > 240.f && !Walk->bQuit)
	{
		Walk->Note(TEXT("ABORTED: four minutes"));
		Walk->Abort();
	}
}

// the chapter bot's Chapter One plays the mandir by this walk's own steps. The same steps, the same taps and the bow's
// hold as -devMandirWalk; no frame or still is asked for, nothing is written, nothing quits, and the report is the
// bot's. 1: it plays (the bot leaves Arin to it this frame). 0: nothing to play (no mandir in the map, the fire not in
// his hand yet or again: the bot's own goal takes it at the ember, and the walk begins from its first step), or the
// chapter has gone on. -1: the walk stopped early (stuck twice on one way, a wait timed out, four minutes): the bot
// ends its run there
int32 LGMandirWalk::BotPlay(ALGGameMode* Mode, float Dt)
{
	const ULGMandir* M = Mode ? Mode->FindMandir() : nullptr;
	ALGCharacter* A = Mode ? WalkArin(Mode) : nullptr;
	if (Active() || !M || !A || !M->HasMandir() || !M->InAltar()) return 0;
	if (M->Scene.Stage == LGM::EStage::Idle)
	{
		// (a respawn at the shrine: the scene is as the save has it, and a bot writes none; no button of the walk's left down)
		if (Walk) { A->BotRelease(TEXT("IA_Walk")); A->BotRelease(TEXT("IA_Pull")); delete Walk; Walk = nullptr; }
		return 0;
	}
	if (!Walk)
	{
		Walk = new FWalk();
		BuildMandirScript();
		Walk->bStarted = true;
		Walk->Yaw = A->GetActorRotation().Yaw;
		Walk->Note(FString::Printf(TEXT("begins (the mandir, played for the chapter bot), %d steps"), Script.Num()));
	}
	if (Walk->bAborted) return -1;
	if (Walk->Step >= Script.Num()) return 0;
	Walk->Clock += Dt;
	if (Script[Walk->Step](Mode, A, Dt)) { ++Walk->Step; Walk->T = 0.f; }
	else Walk->T += Dt;
	// (the walk's own safety stop: never longer than four minutes of play)
	if (Walk->Clock > 240.f && !Walk->bAborted) { Walk->Note(TEXT("ABORTED: four minutes")); Walk->Abort(); }
	if (Walk->bAborted) { A->BotMove(FVector2D::ZeroVector); A->BotRelease(TEXT("IA_Walk")); A->BotRelease(TEXT("IA_Pull")); return -1; }
	return 1;
}
#else
bool LGMandirWalk::Active() { return false; }
void LGMandirWalk::Tick(ALGGameMode*, float) {}
int32 LGMandirWalk::BotPlay(ALGGameMode*, float) { return 0; }
#endif
