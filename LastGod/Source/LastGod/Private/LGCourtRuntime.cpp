// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The courts' life, the Unreal side of LGCore/LGCourt.h: ULGMandir's members for the sthan's court (its bell, the
// cow fed at her head, the story's step at the gate) and the Vishnu courtyard (the bell lines rung on the run, the diyas,
// the east gate and the road out). The rules decide; this drives the pieces Scripts/build_mandir.py placed (actor tags
// SthanBell, SthanCow, MandirChime<i>, MandirYardFlame<i>, MandirExitL, MandirExitR, MandirExitBlock) and plays the sounds.
#include "LGMandirRuntime.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAudio.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGEventsRuntime.h"
#include "LGGameplay.h"
#include "LGGameMode.h"
#include "LGHealthComponent.h"
#include "LGTypes.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace LGM = LGCore::Mandir;
namespace MP = LGCore::Mandir::Plan;
namespace LC = LGCore::Mandir::Court;

namespace
{
	const TCHAR* CowIdlePath = TEXT("/Game/Sthan/Cow/A_SthanCow_Idle.A_SthanCow_Idle");
	const TCHAR* CowEatPath = TEXT("/Game/Sthan/Cow/A_SthanCow_Eat.A_SthanCow_Eat");
	constexpr float ChimeSwingDeg = 24.f;  // a bell's swing at a full ring
	constexpr float ChimePeriod = 0.75f;
	constexpr float FlameLeanDeg = 30.f;   // a diya's flame in his full wake
	constexpr float ExitLeafDeg = 100.f;

	void PlayCowAnim(AActor* Cow, bool bEat)
	{
		USkeletalMeshComponent* Sk = Cow ? Cow->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		if (!Sk) return;
		UAnimSequence* Anim = LoadObject<UAnimSequence>(nullptr, bEat ? CowEatPath : CowIdlePath);
		if (!Anim && bEat) Anim = LoadObject<UAnimSequence>(nullptr, CowIdlePath);
		if (Anim) Sk->PlayAnimation(Anim, true);
	}
}

void ULGMandir::FindCourtPiece(const FString& S, AActor* A)
{
	if (S == TEXT("SthanBell")) { SthanBell = A; SthanBellRot0 = A->GetActorRotation(); }
	else if (S == TEXT("SthanCow")) { Cow = A; CowRot0 = A->GetActorRotation(); }
	else if (S == TEXT("MandirExitL")) { ExitL = A; ExitLRot0 = A->GetActorRotation(); }
	else if (S == TEXT("MandirExitR")) { ExitR = A; ExitRRot0 = A->GetActorRotation(); }
	else if (S == TEXT("MandirExitBlock")) ExitBlock = A;
	else if (S.StartsWith(TEXT("SthanMurti_"))) SthanVariants.Add(S.RightChop(11), A);
	else if (S.StartsWith(TEXT("MandirChime")))
	{
		const int32 I = FCString::Atoi(*S.RightChop(11));
		if (I >= 0 && I < LC::ChimeCount()) { Chimes.Add(I, A); ChimeRot0.Add(I, A->GetActorRotation()); }
	}
	else if (S.StartsWith(TEXT("MandirYardFlame")))
	{
		const int32 I = FCString::Atoi(*S.RightChop(15));
		if (I >= 0 && I < LC::DiyaCount()) { YardFlames.Add(I, A); YardFlameScale.Add(I, A->GetActorScale3D()); }
	}
}

bool ULGMandir::ShowSthanVariant(const FString& Name)
{
	TWeakObjectPtr<AActor>* Want = SthanVariants.Find(Name);
	if (!Want || !Want->IsValid()) return false;
	for (TPair<FString, TWeakObjectPtr<AActor>>& It : SthanVariants)
		if (AActor* V = It.Value.Get()) V->SetActorHiddenInGame(It.Key != Name);
	SthanMurti = *Want;
	UE_LOG(LogLastGod, Log, TEXT("Mandir: the sthan shows the %s murti"), *Name);
	return true;
}

TArray<FString> ULGMandir::SthanVariantNames() const
{
	TArray<FString> Out;
	SthanVariants.GetKeys(Out);
	Out.Sort();
	return Out;
}

// at the holy places he does not move as in a fight: his blades are away, so that the hand he reaches to the bell and
// to the cow is seen, he stands at his ease, and he takes his time to kneel and to rise
static TAutoConsoleVariable<int32> CVarHolyHands(TEXT("lg.HolyHands"), 1, TEXT("1.0.50: at the sthan, in the temple and in Mahadev's court his blades are put away while he rings, feeds and bows, he stands at his ease and goes down on his knees in 0.8 s; 0: a fighter's stance and a kneel in two frames, as 1.0.49"), ECVF_Default);

bool ALGCharacter::HolyHandsOn() { return CVarHolyHands.GetValueOnGameThread() != 0; }

void ALGCharacter::SetHolyHands(bool bOn)
{
	if (bOn == bHolyHands) return;
	bHolyHands = bOn;
	UpdateWeaponVisuals();
	UE_LOG(LogLastGod, Log, TEXT("Mandir: at the sthan his blades are %s"), bOn ? TEXT("put away") : TEXT("in his hands again"));
}

bool ULGMandir::TapSthan()
{
	if (!bSthan) return false;
	ALGCharacter* A = Arin();
	if (!A || A->IsCinematic() || Sthan.Holds()) return false;
	const LGM::Sthan::FWorld W = SthanWorld();
	const LC::ESthanOffer O = SthanCourt.Offer(W, Sthan);
	if (O != LC::ESthanOffer::Bell && O != LC::ESthanOffer::Cow) return false;
	if (!SthanCourt.Tap(W, Sthan)) return false;
	// he turns to what he answers: the bell's pull ring, or her head with the roti
	const FVector To = Ue(O == LC::ESthanOffer::Bell ? LC::SthanBellAnchor(SthanGroundY) : LC::CowAnchor(SthanGroundY));
	if (UCharacterMovementComponent* Move = A->GetCharacterMovement()) Move->StopMovementImmediately();
	const FVector D = (To - A->GetActorLocation()) * FVector(1, 1, 0);
	if (D.SizeSquared() > 100.0) A->SetActorRotation(FRotator(0.f, D.Rotation().Yaw, 0.f));
	if (ULGComboComponent* Combo = A->GetCombo()) Combo->Interrupt();
	LGAnim::Play(A, TEXT("interact"), O == LC::ESthanOffer::Bell ? MP::ReachSeconds + 0.3f : MP::CowFeedSeconds);
	UE_LOG(LogLastGod, Log, TEXT("Mandir: tap, %s"), O == LC::ESthanOffer::Bell ? TEXT("the sthan's bell") : TEXT("the cow"));
	return true;
}

bool ULGMandir::SthanObjective(FText& Out) const
{
	if (!bSthan || Sthan.bDone || Sthan.Holds()) return false;
	Out = SthanCourt.bRung ? NSLOCTEXT("LastGod", "SthanBow", "Bow before Mahadev · hold E") : NSLOCTEXT("LastGod", "SthanBell", "Ring the bell at Mahadev's sthan · E");
	return true;
}

bool ULGMandir::SthanObjectiveTarget(FVector& Out) const
{
	const ALGCharacter* A = Arin();
	if (!A || !bSthan || Sthan.bDone || Sthan.Holds()) return false;
	Out = Ue(SthanCourt.bRung ? LGM::Sthan::PromptAnchor(SthanGroundY) : LC::SthanBellAnchor(SthanGroundY));
	Out.Z = A->GetActorLocation().Z;
	return true;
}

void ULGMandir::TickCourt(float Dt)
{
	if (bSthan)
	{
		const LGM::Sthan::FWorld W = SthanWorld();
		SthanCourt.Step(Dt, W);
		LGM::FEvent E;
		while (SthanCourt.Events.Pop(E)) OnCourtEvent(E);
		if (!bOfferNow && SthanCourt.Offer(W, Sthan) != LC::ESthanOffer::None) bOfferNow = true;
	}
	if (bMandir && bAltar)
	{
		const LGM::FWorld MW = World();
		LC::FWorld YW;
		YW.X = MW.X;
		YW.Z = MW.Z;
		YW.bHeld = MW.bHeld;
		YW.bCarriesFire = Scene.CarriesFire();
		YW.Stage = Scene.Stage;
		YW.bWayReady = Coming.WayReady();      // (the gate waits for Mahadev's court, LGCore::Shiva::FComing::GateWaitMost at most)
		Yard.Step(Dt, YW);
		LGM::FEvent E;
		while (Yard.Events.Pop(E)) OnCourtEvent(E);
	}
}

void ULGMandir::OnCourtEvent(const LGM::FEvent& E)
{
	const char* Key = LGM::EventName(E.Kind);
	// (a bell on the lines and a diya catching are many: logged, not sent as usage events)
	UE_LOG(LogLastGod, Log, TEXT("Mandir: %s%s"), UTF8_TO_TCHAR(Key), E.Index >= 0 ? *FString::Printf(TEXT(" %d"), E.Index) : TEXT(""));
	if (E.Kind != LGM::EEvent::ChimeRung && E.Kind != LGM::EEvent::DiyaCaught) LGEventsRuntime::StageReached(1, UTF8_TO_TCHAR(Key));
	ALGCharacter* A = Arin();
	switch (E.Kind)
	{
	case LGM::EEvent::SthanBellRung:
		SthanBellT = 0.f;
		LGAudio::Play(Mode.Get(), SthanBell.IsValid() ? SthanBell->GetActorLocation() : Ue(LC::SthanBellAnchor(SthanGroundY)), { TEXT("sthan_bell") }, 0.9f, 1.f);
		break;
	case LGM::EEvent::CowFeedBegun:
		bCowEating = true;
		PlayCowAnim(Cow.Get(), true);
		break;
	case LGM::EEvent::CowFed:
		bCowEating = false;
		PlayCowAnim(Cow.Get(), false);
		if (A && A->GetHealth()) A->GetHealth()->Heal(A->GetHealth()->GetMaxHealth() * LC::FSthanCourt::Heal());
		// the context: what feeding her was, and what it gave (a line at the screen's foot, never over a murti)
		if (UWorld* W = GetWorld())
			if (ULGProgressSubsystem* P = W->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("Gau seva: the cow is fed, and some of your health returns"), ULGProgressSubsystem::Amber, 3.0f);
		LGAudio::Play(Mode.Get(), Ue(LC::CowAnchor(SthanGroundY)), { TEXT("orb_health") }, 0.55f, 0.f);
		break;
	case LGM::EEvent::CowFeedDropped:
		bCowEating = false;
		PlayCowAnim(Cow.Get(), false);
		break;
	case LGM::EEvent::ChimeRung:
	{
		const LGM::FPoint C = LC::ChimeAt(E.Index);
		const float Hit = Yard.ChimeHit[FMath::Clamp(E.Index, 0, LC::FCourtyard::MaxChimes - 1)];
		LGAudio::Play(Mode.Get(), Ue(LGM::FPoint{ C.X, C.Z, MP::CourtFloorY + C.Y }), { TEXT("mandir_chime_0"), TEXT("mandir_chime_1"), TEXT("mandir_chime_2") }, 0.2f + 0.35f * Hit, 3.f);
		break;
	}
	case LGM::EEvent::DiyaCaught:
	{
		const LGM::FSpot S = LC::DiyaAt(E.Index);
		LGAudio::Play(Mode.Get(), Ue(LGM::FPoint{ S.X, S.Z, MP::CourtFloorY + MP::TulsiUp }), { TEXT("mandir_catch") }, 0.35f, 4.f);
		break;
	}
	case LGM::EEvent::ExitOpening:
		LGAudio::Play(Mode.Get(), Ue(LGM::FPoint{ MP::Court.X1, MP::ZOf(MP::ExitF), MP::CourtFloorY + 1.5 }), { TEXT("mandir_door") }, 0.7f, 0.f);
		break;
	case LGM::EEvent::ExitReached:
		// the road east: Chapter One goes on, walked into, not cut to (the ember's E still ends it too). With Mahadev's open
		// court in the map (lg.ShivaCourt) the road runs on through it: its bow is the chapter's end (LGShivaRuntime.cpp)
		if (!bChapterOn && Mode.IsValid() && LGCore::Shiva::ExitEndsChapter(bShiva))
		{
			bChapterOn = true;
			Mode->BeginStage(ELGStage::Complete);
		}
		break;
	default:
		break;
	}
}

void ULGMandir::ApplyCourt(float Dt)
{
	// the sthan's bell: a smaller bell than the mandir's, a quicker swing, toward and away from him as he stands in the
	// opening facing the murti (JS x, UE Y: a roll)
	SthanBellT += Dt;
	if (AActor* B = SthanBell.Get())
	{
		const float Angle = SthanBellT < 4.f ? 14.f * FMath::Exp(-SthanBellT / 0.9f) * FMath::Sin(SthanBellT * 2.f * UE_PI / 1.1f) : 0.f;
		B->SetActorRotation(SthanBellRot0 + FRotator(0.f, 0.f, Angle));
	}
	// the cow turns toward him when he is near; while she eats, back to straight, and to him again after
	// (LGCore::Mandir::Court::CowTurnStep: her trough is under her muzzle as her eat clip lowers it straight ahead)
	if (AActor* C = Cow.Get())
	{
		const ALGCharacter* A = Arin();
		float Want = 0.f;
		if (A && LC::FSthanCourt::CowLooks(SthanWorld()))
		{
			const FVector To = (A->GetActorLocation() - C->GetActorLocation()) * FVector(1, 1, 0);
			if (To.SizeSquared() > 1.0) Want = static_cast<float>(FMath::FindDeltaAngleDegrees(CowRot0.Yaw, To.Rotation().Yaw));
		}
		LC::CowTurnStep(CowTurn, CowTurnRate, Want, bCowEating, Dt);
		C->SetActorRotation(CowRot0 + FRotator(0.f, CowTurn, 0.f));
	}
	if (!bMandir) return;
	// the bell lines: each bell swings across its rope (the rope runs along JS x, UE Y: a pitch) with its ring
	for (const TPair<int32, TWeakObjectPtr<AActor>>& It : Chimes)
	{
		AActor* B = It.Value.Get();
		if (!B) continue;
		const float S = Yard.Swing(It.Key);
		const float T = Yard.ChimeT[It.Key];
		const float Angle = S > 0.f ? ChimeSwingDeg * S * FMath::Sin(T * 2.f * UE_PI / ChimePeriod) : 0.f;
		B->SetActorRotation(ChimeRot0[It.Key] + FRotator(Angle, 0.f, 0.f));
	}
	// the courtyard's diyas: dark until lit; a lit flame dips and leans out of his way, and flares with the bell
	for (const TPair<int32, TWeakObjectPtr<AActor>>& It : YardFlames)
	{
		AActor* F = It.Value.Get();
		if (!F) continue;
		const int32 I = It.Key;
		const bool bLit = Yard.DiyaLit(I);
		F->SetActorHiddenInGame(!bLit);
		if (!bLit) continue;
		const float Wk = Yard.Wake[I];
		const float Flick = 1.f + 0.06f * FMath::Sin(Clock * 11.f + I * 1.7f) + 0.04f * FMath::Sin(Clock * 23.f + I);
		F->SetActorScale3D(YardFlameScale[I] * Flick * (1.f + 0.6f * Yard.Flare) * FVector(1.f, 1.f, 1.f - 0.3f * Wk));
		// lean: JS (x, z) to UE (-z, x), a tilt about the horizontal axis across it
		const FVector Dir(-Yard.LeanZ[I], Yard.LeanX[I], 0.f);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Dir.GetSafeNormal());
		const FQuat Q = Wk > 0.f && !Axis.IsNearlyZero() ? FQuat(Axis.GetSafeNormal(), FMath::DegreesToRadians(FlameLeanDeg * Wk)) : FQuat::Identity;
		F->SetActorRotation(Q.Rotator());
	}
	// the east gate's leaves swing outward; its blocker goes once they are most of the way
	const float Open = Yard.ExitOpen();
	const float Ease = Open * Open * (3.f - 2.f * Open);
	if (AActor* L = ExitL.Get()) L->SetActorRotation(ExitLRot0 + FRotator(0.f, ExitLeafDeg * Ease, 0.f));
	if (AActor* R = ExitR.Get()) R->SetActorRotation(ExitRRot0 + FRotator(0.f, -ExitLeafDeg * Ease, 0.f));
	if (AActor* K = ExitBlock.Get()) K->SetActorEnableCollision(Open < 0.6f);
}
