// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the Warden's hammer (LGCore/LGHammer.h). Veyr's finisher, played by ALGEnemy: in his
// third phase the blows stop at a tenth of his health; with Arin near, his next overhead slam is caught and the fight
// becomes a close two-shot in slow motion: RESIST (tap fast), TWIST (swipe), RIP (hold), Arin spins with the hammer,
// STRIKE (tap): the killing blow, a long hit-stop, the ground cracking, the sting, then the title card "The Warden's
// Hammer" and a lesson that has the player slam with it at once. A missed prompt: Veyr shoves Arin back (6% of his
// health) and the finisher arms again 2.5 s later from the catch. A bot's run passes the prompts by itself. Then the
// hammer is Arin's, played by ALGCharacter: Veyr's body drawn with its hammer section only, scaled to
// Arin, in his right hand; X / D-pad left / the phone's HAMMER disc swap it with the chains; LIGHT strings three heavy
// blows, HEAVY held 0.6 s slams with Veyr's red ring and shockwave. The Rimeshells' shell (blades glance off, the
// hammer cracks it) is played here too.
#include "LGEnemy.h"
#include "LastGod.h"
#include "LGAnim.h"
#include "LGAttackTokenSubsystem.h"
#include "LGAudio.h"
#include "LGCameraRig.h"
#include "LGCore/LGBeat.h"
#include "LGCore/LGControls.h"
#include "LGEventsRuntime.h"
#include "LGCharacter.h"
#include "LGComboComponent.h"
#include "LGFX.h"
#include "LGGameMode.h"
#include "LGGameplay.h"
#include "LGHealthComponent.h"
#include "LGHitStopSubsystem.h"
#include "LGHUD.h"
#include "LGTouch.h"
#include "LGMusic.h"
#include "LGRuleName.h"
#include "LGSave.h"
#include "LGTetherComponent.h"
#include "LGTypes.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHammerFinisher(TEXT("lg.HammerFinisher"), 1, TEXT("1.0.42: Veyr's hammer finisher in his third phase (0: he falls to blows as in 1.0.41, and no hammer)"));
	TAutoConsoleVariable<int32> CVarHammerFinisherV3(TEXT("lg.HammerFinisherV3"), 1, TEXT("1.0.42 v3: Veyr's finisher as paired clips on both bodies with the scene's own lens (LGHammerV3Runtime.cpp); 0 = v2 (prompts and slow motion over the fight's lens and clips)"));
	TAutoConsoleVariable<float> CVarQAVeyrHealth(TEXT("lg.QAVeyrHealth"), 0.f, TEXT("QA (test triggers only, default 0): a bot's or bench's Veyr starts at this share of his health (0.12: his third phase, a blow from the finisher), so a device run reaches the finisher"));
	TAutoConsoleVariable<float> CVarQAArinHealth(TEXT("lg.QAArinHealth"), 0.f, TEXT("QA (test triggers only, default 0): a bot's Arin is held at or under this share of his health while Veyr is in his third phase (0.06: the finisher's miss at the health its shove takes)"));
	TAutoConsoleVariable<float> CVarQAFinisherAuto(TEXT("lg.QAFinisherAuto"), 0.5f, TEXT("QA: seconds a bot's run holds each finisher prompt before it passes it (recordings: 1.5 shows each prompt)"));
	TAutoConsoleVariable<int32> CVarQAFinisherMiss(TEXT("lg.QAFinisherMiss"), -1, TEXT("QA: a bot's run lets this finisher prompt run out on its first try (0 RESIST, 1 TWIST, 2 RIP, 3 STRIKE), then passes the second try; -1 never"));
	TAutoConsoleVariable<int32> CVarHammerBack(TEXT("lg.HammerBack"), 1, TEXT("1.0.42: the hammer rides across Arin's back while it is not in his hand, drawn from there and put back there by the swap (0: it vanishes when put away, as before)"));
	TAutoConsoleVariable<float> CVarHammerBackOff(TEXT("lg.HammerBackOff"), 17.f, TEXT("lg.HammerBack: how far behind his spine the hammer rides, cm at the mesh's own size"));
	TAutoConsoleVariable<float> CVarHammerBackUp(TEXT("lg.HammerBackUp"), 114.f, TEXT("lg.HammerBack: how high on his back the hammer's grip bone (mid-haft) rides, cm at the mesh's own size"));
	TAutoConsoleVariable<float> CVarHammerBackTilt(TEXT("lg.HammerBackTilt"), 30.f, TEXT("lg.HammerBack: the haft's lean off upright toward his right shoulder, degrees"));
	TAutoConsoleVariable<int32> CVarHammerRest(TEXT("lg.HammerRest"), 1, TEXT("1.0.42: drawn and his hands free, the hammer rests on his right shoulder, his fist on its grip (0 = it follows his hand through the walk and run clips, as before)"));
	TAutoConsoleVariable<float> CVarHammerRestTilt(TEXT("lg.HammerRestTilt"), 10.f, TEXT("lg.HammerRest: how steeply the haft climbs back over his shoulder, degrees"));
	TAutoConsoleVariable<float> CVarHammerRestUp(TEXT("lg.HammerRestUp"), 9.f, TEXT("lg.HammerRest: the haft's height over his shoulder joint, cm at the mesh's own size"));
	TAutoConsoleVariable<int32> CVarHammerSwings(TEXT("lg.HammerSwings"), 1, TEXT("1.0.42: the hammer's own two-handed blows (HM1b..HMSb, authored on his body for its weight); 0 = the sword clips it borrowed before"));
	TAutoConsoleVariable<int32> CVarQAHammerWhole(TEXT("lg.QAHammerWhole"), 0, TEXT("QA: draw Veyr's whole body in Arin's hand (the hammer's other sections not hidden), to see the component draw"));
	TAutoConsoleVariable<int32> CVarQAHammer(TEXT("lg.QAHammer"), 0, TEXT("QA: a bot's run starts the chapter with the hammer drawn (its LIGHT and HEAVY play the hammer), and logs each blow"));
	TAutoConsoleVariable<float> CVarAttackBuffer(TEXT("lg.AttackBuffer"), LGCore::Hammer::BufferLife, TEXT("1.0.49: how long a hammer press Arin could not act on (a stagger, a roll, a cast) is kept for his first free tick, seconds (0 = dropped, as before)"));
	TAutoConsoleVariable<int32> CVarHammerString(TEXT("lg.HammerString"), 1, TEXT("1.0.49 combat: the hammer's string is four blows (HM1, HM2, HM3, the slam) and keeps its place 0.5 s after a blow; 0 plays 1.0.48's three-blow string (before / after)"));
	TAutoConsoleVariable<int32> CVarQAHammerTaps(TEXT("lg.QAHammerTaps"), 0, TEXT("QA: log every hammer press and release, what it did, why Arin was not free, and what became of a buffered press"));
	namespace H = LGCore::Hammer;
	const FLinearColor HammerRed(1.f, 0.22f, 0.04f);
	const int32 HammerRingMarks = 16;
	constexpr float FinisherStandCm = 150.f; // (v2: chest to chest over the haft; v1 stood 1.9 m off)

	bool FinisherOn() { return CVarHammerFinisher.GetValueOnGameThread() != 0; }

	// Veyr's hammer leaves his hands: its section hidden on every body he wears (the boss look may add one)
	void HideWardenHammer(AActor* Veyr, const FString& Slot)
	{
		TArray<USkeletalMeshComponent*> Bodies;
		Veyr->GetComponents<USkeletalMeshComponent>(Bodies);
		int32 N = 0;
		for (USkeletalMeshComponent* B : Bodies) N += LG::ShowSlots(B, { Slot }, false);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: his hammer hidden (%d sections on %d bodies)"), N, Bodies.Num());
	}

	const H::WeaponData* LoadWeapons()
	{
		static H::WeaponData Data;
		static bool bTried = false, bOk = false;
		if (!bTried)
		{
			bTried = true;
			FString Text;
			std::string Err;
			bOk = FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Weapons.json"))) && H::ParseWeapons(TCHAR_TO_UTF8(*Text), Data, &Err);
			UE_LOG(LogLastGod, Log, TEXT("Hammer: Data/Weapons.json %s"), bOk ? TEXT("read") : *FString::Printf(TEXT("not usable (%s)"), UTF8_TO_TCHAR(Err.c_str())));
		}
		return bOk ? &Data : nullptr;
	}
}

// ---------------- the finisher (ALGEnemy) ----------------
float ALGEnemy::FinisherFloor(float Amount) const
{
	if (Kind != ELGFoeKind::Veyr || !VeyrPhased() || !FinisherOn()) return Amount;
	return H::ClampToFloor(Health->GetHealth(), Health->GetMaxHealth(), Amount, VeyrState.Phase, HammerFinisher.bWon);
}

void ALGEnemy::FinisherPress()
{
	// the Drowned King's beatdown takes the same inputs (LGMardunRuntime.cpp)
	if (MardunFinish.Active()) { OnMardunFinish(MardunFinish.Press()); return; }
	// (a bot's run is passed by the auto thumb alone, lg.QAFinisherAuto after each prompt shows: its own attack presses
	// would pass STRIKE the frame it appeared and no run would show the beat)
	if (HammerFinisher.bAuto) return;
	const H::EEvent E = HammerFinisher.Press();
	if (E != H::EEvent::None) FinisherBeat(E);
}
void ALGEnemy::FinisherRelease() { if (MardunFinish.Active()) { OnMardunFinish(MardunFinish.Release()); return; } HammerFinisher.Release(); }
void ALGEnemy::FinisherSwipe() { if (MardunFinish.Active()) { OnMardunFinish(MardunFinish.Swipe()); return; } const H::EEvent E = HammerFinisher.Swipe(); if (E != H::EEvent::None) FinisherBeat(E); }

bool ALGEnemy::FinisherView(FString& Input, FString& Action, FString& Line, float& Left, float& Fill, FVector& Anchor) const
{
	// the Drowned King's beatdown: the hand's word, the blow, the window; over the link on his chest
	if (MardunFinish.Active())
	{
		if (!MardunFinish.PromptUp()) return false;
		const LGCore::MardunFight::Beat& B = MardunFinish.Current();
		Input = B.Prompt == LGCore::MardunFight::EPrompt::Tap ? TEXT("TAP") : B.Prompt == LGCore::MardunFight::EPrompt::Hold ? TEXT("HOLD") : TEXT("SWIPE");
		Action = UTF8_TO_TCHAR(B.Word);
		Line = UTF8_TO_TCHAR(B.Line);
		Left = MardunFinish.Left();
		Fill = MardunFinish.Fill();
		const ALGCharacter* Ar = const_cast<ALGEnemy*>(this)->Arin();
		Anchor = Ar ? FMath::Lerp(Ar->GetActorLocation() + FVector(0, 0, 120.f), GetActorLocation() + FVector(0, 0, 0.45f * BodyHeight()), 0.5f) : GetActorLocation();
		return true;
	}
	if (!HammerFinisher.PromptUp()) return false;
	const H::EPrompt P = HammerFinisher.Current();
	Input = UTF8_TO_TCHAR(H::PromptInput(P));
	Action = UTF8_TO_TCHAR(H::PromptWord(P));
	Line = UTF8_TO_TCHAR(H::PromptLine(P));
	// (the beatdown: its own word, a tap)
	if (HammerFinisher.PoundWaits()) { Input = TEXT("TAP"); Action = UTF8_TO_TCHAR(H::PoundWord); Line = UTF8_TO_TCHAR(H::PoundLine); }
	Left = HammerFinisher.Left();
	Fill = HammerFinisher.Fill();
	// over the clash: between the two of them, at the height the hammer is held
	const ALGCharacter* A = const_cast<ALGEnemy*>(this)->Arin();
	const FVector Mid = A ? (A->GetActorLocation() + GetActorLocation()) * 0.5f : GetActorLocation();
	Anchor = Mid + FVector(0, 0, 150.f);
	// v3: at Arin's hands (on the haft, or on the hammer once it is his), a little above them
	if (bV3Scene && A && A->GetMesh() && A->GetMesh()->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE)
	{
		Anchor = (A->GetMesh()->GetBoneLocation(TEXT("hand_r")) + A->GetMesh()->GetBoneLocation(TEXT("hand_l"))) * 0.5f + FVector(0, 0, 35.f);
		// (the hammer his, raised by his head: the word a step toward Veyr, in the open between them, so it covers
		// neither his face nor the hammer: run f11)
		if (HammerFinisher.HammerWithArin()) Anchor += (GetActorLocation() - A->GetActorLocation()).GetSafeNormal2D() * 120.f - FVector(0, 0, 25.f);
	}
	return true;
}

// time under the finisher: a third while a prompt is up (FinisherBeat's hit-stops freeze the two of them on top)
static void FinisherTime(ALGEnemy* Veyr, float Scale)
{
	if (FMath::IsNearlyEqual(Scale, 1.f))
	{
		if (Veyr->bFinisherSlowed) { UGameplayStatics::SetGlobalTimeDilation(Veyr, 1.f); Veyr->bFinisherSlowed = false; }
		return;
	}
	if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(Veyr), Scale, 0.01f)) UGameplayStatics::SetGlobalTimeDilation(Veyr, Scale);
	Veyr->bFinisherSlowed = true;
}

bool ALGEnemy::TickHammerFinisher(float Dt)
{
	// (v3: a scene let go by a miss sets his body back on his own ground)
	if (Kind == ELGFoeKind::Veyr && !bV3Scene && V3Sink != 0.f) SetV3Sink(FMath::Abs(V3Sink) < 0.5f ? 0.f : V3Sink * FMath::Exp(-Dt * 8.f));
	if (Kind != ELGFoeKind::Veyr || !VeyrPhased() || !FinisherOn() || IsDead())
	{
		if (bFinisherSlowed) FinisherTime(this, 1.f);
		// (a dead Veyr lets go of Arin: while he was still Arin's finisher foe the hammer could neither swing nor be
		// put away after the kill)
		if (ALGCharacter* Held = IsDead() ? Arin() : nullptr; Held && Held->GetFinisherFoe() == this) Held->SetFinisherFoe(nullptr);
		return false;
	}
	{
		// (QA: held at or under the share for the whole run: a bench scene starts him at a phase's retry health after
		// his first tick, which undid a one-time cut on the tablet)
		const float Share = CVarQAVeyrHealth.GetValueOnGameThread();
		const ALGGameMode* QAMode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		if (Share > 0.f && Share < 1.f && QAMode && QAMode->IsAutomated() && GetHealthFraction() > Share + 0.005f)
		{
			Health->ApplyDamage(Health->GetHealth() - Health->GetMaxHealth() * Share);
			if (!bQAHealthSet) UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: QA hold at %.0f%% health"), Share * 100.f);
			bQAHealthSet = true;
		}
		const float Mine = CVarQAArinHealth.GetValueOnGameThread();
		ALGCharacter* Low = Mine > 0.f && Mine < 1.f && QAMode && QAMode->IsAutomated() && VeyrState.Phase >= 3 ? Arin() : nullptr;
		if (Low && Low->GetHealth() && !Low->GetHealth()->IsDead() && Low->GetHealth()->GetHealth() > Low->GetHealth()->GetMaxHealth() * Mine + 0.5f)
		{
			Low->GetHealth()->ApplyDamage(Low->GetHealth()->GetHealth() - Low->GetHealth()->GetMaxHealth() * Mine);
			static bool bSaid = false; // (he mends between blows: held again every frame, said once)
			if (!bSaid) UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: QA hold of Arin at %.0f%% health (%.0f of %.0f)"), Mine * 100.f, Low->GetHealth()->GetHealth(), Low->GetHealth()->GetMaxHealth());
			bSaid = true;
		}
	}
	// v2: the finisher counts real seconds: its windows must not stretch with the slow motion it brings, nor stop under
	// a hit-stop's freeze of Veyr (Dt here is his dilated time)
	const float Real = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	(void)Dt;
	ALGCharacter* A = Arin();
	// (Arin's copy of the hammer is made here, hidden, long before the swap. A phone does not draw a new mesh until its
	// shaders are compiled (r.PSOPrecache.ProxyCreationStrategy 1): made on the swap frame, as it was, Veyr's hammer was
	// hidden and Arin's was not drawn for three seconds. Tablet, r58: his hands empty from the rip to the leap)
	if (A && !bV3HammerWarmed) { bV3HammerWarmed = true; A->WarmFinisherHammer(); }
	if (!HammerFinisher.Active())
	{
		FinisherTime(this, 1.f);
		if (A && A->GetCameraRig()) A->GetCameraRig()->SetFinisherShot(0);
		const H::EEvent Idle = HammerFinisher.Tick(Real);
		if (Idle == H::EEvent::Rearmed) UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: armed again (%d missed)"), HammerFinisher.Fails);
		if (Idle == H::EEvent::Rearmed || HammerFinisher.Phase == H::EPhase::Cooldown) if (A && A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		if (!A || A->IsCinematic() || VeyrState.InTurn() || InBossMove()) return false;
		const float DistM = FVector::Dist2D(A->GetActorLocation(), GetActorLocation()) / 100.f;
		const bool bFree = A->IsFreeToAttack() && A->IsGrounded() && !A->GetHealth()->IsDead();
		if (!HammerFinisher.CanStart(VeyrState.Phase, GetHealthFraction(), DistM, bFree)) return false;
		const ALGGameMode* Mode = GetWorld()->GetAuthGameMode<ALGGameMode>();
		HammerFinisher.AutoAfter = FMath::Clamp(CVarQAFinisherAuto.GetValueOnGameThread(), 0.1f, 2.5f);
		HammerFinisher.AutoMissStep = CVarQAFinisherMiss.GetValueOnGameThread();
		HammerFinisher.bV3 = CVarHammerFinisherV3.GetValueOnGameThread() != 0;
		FinisherBeat(HammerFinisher.Start(Mode && Mode->IsAutomated()));
	}
	if (!A || A->GetHealth()->IsDead())
	{
		HammerFinisher.Abort();
		if (HammerFinisher.bV3) EndFinisherV3(A, false);
		FinisherTime(this, 1.f);
		if (A && A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		if (A && A->GetCameraRig()) A->GetCameraRig()->SetFinisherShot(0);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: aborted (Arin down)"));
		return false;
	}
	// v3: the paired clips, the line, the hands and the scene's lens (LGHammerV3Runtime.cpp)
	if (HammerFinisher.bV3)
	{
		TickFinisherV3(A, Real, Dt);
		if (!HammerFinisher.Active() && A->GetFinisherFoe() == this && HammerFinisher.Phase != H::EPhase::Shoved) A->SetFinisherFoe(nullptr);
		return HammerFinisher.Active() && !IsDead();
	}
	const float Before = HammerFinisher.T;
	const H::EEvent E = HammerFinisher.Tick(Real);
	if (E != H::EEvent::None) FinisherBeat(E);
	FinisherTime(this, HammerFinisher.TimeScale());
	if (ULGCameraRig* Rig = A->GetCameraRig()) Rig->SetFinisherShot(HammerFinisher.Shot());
	// the blow lands partway into the won beat: he falls by Arin's hit, through the usual death
	if (HammerFinisher.Phase == H::EPhase::Won && Before < H::KillAt && HammerFinisher.T >= H::KillAt)
	{
		FLGHit Hit;
		Hit.Damage = Health->GetMaxHealth() * 2.f;
		Hit.Stagger = ELGStagger::Knockdown;
		Hit.Push = 2.f;
		Hit.Source = ELGSource::Heavy;
		Hit.bBreakPoise = true;
		Hit.bReact = false;
		Hit.MoveId = TEXT("HMS");
		Hit.From = A->GetActorLocation();
		Hit.Contact = GetActorLocation() + FVector(0, 0, 120.f);
		const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		// the ground cracks under him: the crack and the shockwave, Veyr's own red ring, the slam's sound, a long hit-stop
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("crack"), Feet, GetActorRotation(), 1.f, 2.2f);
			FX->Spawn(TEXT("shockwave"), Feet, GetActorRotation(), 1.f, 1.8f);
		}
		ShowBossRing(Feet, 3.5f, 1.f);
		LGAudio::Event(this, TEXT("hammer.slam"), Feet, 1.f, TEXT("finisher kill"));
		if (ULGCameraRig* Rig = A->GetCameraRig()) { Rig->AddTrauma(0.8f); Rig->FovKick(-5.f); Rig->Impact(1.f, 0.f, -0.6f, 0.f); }
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>()) Stop->Freeze(A, this, H::KillHitStop);
		ReceiveHit(Hit);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: the blow with his own hammer (dead %d)"), IsDead() ? 1 : 0);
		// (he is dead: the next tick returns at the top; time and the lens are put back here)
		FinisherTime(this, 1.f);
		A->SetFinisherFoe(nullptr);
		A->StartHammerCard();
		return false;
	}
	if (!HammerFinisher.Active())
	{
		if (A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		return false;
	}
	// the scene holds: the others wait, Arin stands before him facing him (not while he is shoved off), Veyr faces Arin
	if (ULGAttackTokenSubsystem* Tok = GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>()) Tok->DelayAttacks(0.5f);
	const FVector ToArin = (A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!ToArin.IsNearlyZero()) SetActorRotation(FRotator(0.f, ToArin.Rotation().Yaw, 0.f));
	if (HammerFinisher.Phase != H::EPhase::Shoved)
	{
		// (close in: the two of them chest to chest over the haft, closer than v1's 1.9 m)
		const FVector Want = GetActorLocation() + (ToArin.IsNearlyZero() ? GetActorForwardVector() : ToArin) * FinisherStandCm * FMath::Max(1.f, GetActorScale3D().X * 0.7f);
		const FVector At = FMath::VInterpTo(A->GetActorLocation(), FVector(Want.X, Want.Y, A->GetActorLocation().Z), Dt, 8.f);
		A->SetActorLocation(At, true);
		A->SetActorRotation(FRotator(0.f, (-ToArin).Rotation().Yaw, 0.f));
		A->GetCharacterMovement()->StopMovementImmediately();
	}
	return true;
}

void ALGEnemy::FinisherBeat(LGCore::Hammer::EEvent E)
{
	if (HammerFinisher.bV3) { FinisherBeatV3(E); return; }
	ALGCharacter* A = Arin();
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>();
	ULGCameraRig* Rig = A ? A->GetCameraRig() : nullptr;
	const FVector Chest = GetActorLocation() + FVector(0, 0, 110.f * GetActorScale3D().Z);
	const FVector Haft = A ? (A->GetActorLocation() + GetActorLocation()) * 0.5f + FVector(0, 0, 150.f) : Chest;
	switch (E)
	{
	case H::EEvent::Started:
		// his overhead slam: the finisher begins as his attack, and Arin answers it
		if (InBossMove()) EndBossMove();
		KindAttack = NAME_None;
		ComboLeft = 0;
		ShowVeyrMarks(false, 0.f);
		SetState(ELGFoeState::Stagger, 30.f);
		LGAnim::Play(this, TEXT("Foe_Heavy"), 0.9f);
		SetTell(24.f, FLinearColor(1.f, 0.35f, 0.1f));
		if (A)
		{
			A->SetFinisherFoe(this);
			A->BotLockOn(this);
			if (Rig) Rig->FovKick(-6.f);
		}
		LGAudio::Event(this, TEXT("hammer.whoosh"), Chest, 1.f, TEXT("finisher slam"));
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>(); P && HammerFinisher.Starts == 1)
			P->Toast(TEXT("He brings the hammer down. Catch it, take it."), ULGProgressSubsystem::Ember, 2.4f);
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: started (%s, try %d, %d missed)"), HammerFinisher.bAuto ? TEXT("auto") : TEXT("player"), HammerFinisher.Starts, HammerFinisher.Fails);
		break;
	case H::EEvent::Caught:
		// the haft caught overhead: the clang, sparks at the hands, a short freeze, the lens shoved
		if (A) LGAnim::Play(A, TEXT("RP"), 0.6f);
		LGAudio::Event(this, TEXT("hammer.clang"), Haft, 1.f, TEXT("hammer caught"));
		if (FX) FX->Spawn(TEXT("veyrHit"), Haft, GetActorRotation(), 0.8f, 1.f);
		if (Stop && A) Stop->Freeze(A, this, H::CatchHitStop);
		if (Rig) { Rig->AddTrauma(0.4f); Rig->Impact(0.7f, 0.f, -0.5f, 0.f); }
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: his slam caught"));
		break;
	case H::EEvent::PromptShown:
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: prompt %s / %s (%.1f s)"), UTF8_TO_TCHAR(H::PromptWord(HammerFinisher.Current())), UTF8_TO_TCHAR(H::PromptInput(HammerFinisher.Current())), HammerFinisher.Window());
		LGAudio::Event(this, TEXT("finisher.prompt"), Chest, 0.8f);
		break;
	case H::EEvent::Mashed:
		// each tap pushes the weight back up a little: a creak of iron and a nudge of the lens
		if (Rig) Rig->AddTrauma(0.07f);
		if ((HammerFinisher.Mashes % 2) == 1) LGAudio::Event(this, TEXT("hit.shield"), Haft, 0.35f, TEXT("hammer strain"));
		break;
	case H::EEvent::StepPassed:
	{
		const int32 Done = HammerFinisher.Step; // 1 RESIST, 2 TWIST, 3 RIP
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: step %d passed"), Done);
		if (Stop && A) Stop->Freeze(A, this, H::StepHitStop);
		if (Done == 1 && A)
		{
			// RESIST: the hammer driven back up over their heads; Veyr reels
			LGAnim::Play(A, TEXT("UD"), 0.7f);
			LGAnim::Play(this, TEXT("Foe_Hit"), 1.f);
			LGAudio::Event(this, TEXT("hammer.clang"), Haft, 0.9f, TEXT("hammer resist"));
			if (Rig) Rig->AddTrauma(0.3f);
		}
		else if (Done == 2 && A)
		{
			// TWIST: the haft turned in his grip; his wrists give
			LGAnim::Play(A, TEXT("RP"), 0.5f);
			LGAnim::Play(this, TEXT("Foe_Hit_Left"), 1.f);
			LGAudio::Event(this, TEXT("hammer.clang"), Haft, 0.8f, TEXT("hammer twist"));
			if (FX) FX->Spawn(TEXT("veyrHit"), Haft, GetActorRotation(), 0.5f, 0.8f);
			if (Rig) { Rig->AddTrauma(0.3f); Rig->Impact(0.5f, 0.8f, 0.f, 0.f); }
		}
		else if (A && (Done == 3 || HammerFinisher.StrikeAlone()))
		{
			// RIP: the hammer leaves Veyr's hands for Arin's, and Arin spins with its weight
			LGAnim::Play(this, TEXT("Foe_Hit"), 1.f);
			if (const H::WeaponData* W = LoadWeapons()) HideWardenHammer(this, UTF8_TO_TCHAR(W->Slot.c_str()));
			A->GrantHammer(true);
			LGAnim::Play(A, TEXT("HM3"), 0.9f);
			LGAudio::Event(this, TEXT("hammer.whoosh"), Haft, 1.f, TEXT("hammer rip and spin"));
			if (Rig) { Rig->AddTrauma(0.45f); Rig->FovKick(4.f); }
		}
		break;
	}
	case H::EEvent::Won:
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: won (%d tries, %d missed)"), HammerFinisher.Starts, HammerFinisher.Fails);
		if (A)
		{
			if (const H::WeaponData* W = LoadWeapons()) HideWardenHammer(this, UTF8_TO_TCHAR(W->Slot.c_str()));
			A->GrantHammer(true);
			LGAnim::Play(A, TEXT("HMS"), 1.1f);
			LGAudio::Event(this, TEXT("hammer.whoosh"), Haft, 1.f, TEXT("hammer strike"));
		}
		ULGMusicSubsystem::HammerSting(this);
		break;
	case H::EEvent::Failed:
	{
		// he throws Arin off: a shove, 6% of his health, the fight goes on and the finisher arms again from the catch
		UE_LOG(LogLastGod, Log, TEXT("Veyr finisher: prompt missed (%d), he shoves Arin off"), HammerFinisher.Fails);
		LGAnim::Play(this, TEXT("Foe_Strike"), 1.f);
		if (A)
		{
			const FVector Away = (A->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			A->LaunchCharacter(Away * 650.f + FVector(0, 0, 220.f), true, true);
			A->GetHealth()->ApplyDamage(H::ShoveDamage(A->GetHealth()->GetHealth(), A->GetHealth()->GetMaxHealth()));
			if (Health && !IsDead()) Health->Heal(Health->GetMaxHealth() * H::MissHealShare);
			if (Rig) Rig->AddTrauma(0.4f);
		}
		LGAudio::Event(this, TEXT("hammer.impact"), Haft, 0.8f, TEXT("finisher shove"));
		if (FX) FX->Spawn(TEXT("shockwave"), GetActorLocation(), GetActorRotation(), 0.5f, 0.8f);
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
			P->Toast(HammerFinisher.StrikeAlone() ? TEXT("Close in again: one tap takes it") : TEXT("He throws you off. Close in again"), ULGProgressSubsystem::Ember, 2.4f);
		break;
	}
	case H::EEvent::Finished:
		if (A && A->GetFinisherFoe() == this) A->SetFinisherFoe(nullptr);
		break;
	default:
		break;
	}
}

// ---------------- the shell (Rimeshells) ----------------
void ALGEnemy::MakeShelled()
{
	// (lg.HammerFinisher 0: no hammer, so no shell it could never crack)
	if (!FinisherOn()) return;
	Shell.Arm();
	TintShell();
	if (NameOverride.IsEmpty()) NameOverride = FText::FromString(TEXT("Rimeshell"));
	UE_LOG(LogLastGod, Log, TEXT("Shell: %s wears a shell (%d)"), *GetName(), Shell.Left);
}

void ALGEnemy::TintShell()
{
	// the shell drawn as the ice the Drowned King wears (MI_BossIce, made for skinned bodies) over the whole body while
	// it holds; the body's own materials come back when it breaks
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body) return;
	if (Shell.Intact())
	{
		UMaterialInterface* Ice = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Bosses/Materials/MI_BossIce.MI_BossIce"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Ice) { UE_LOG(LogLastGod, Warning, TEXT("Shell: no MI_BossIce")); return; }
		if (ShellWas.Num() == 0) for (int32 I = 0; I < Body->GetNumMaterials(); ++I) ShellWas.Add(Body->GetMaterial(I));
		for (int32 I = 0; I < Body->GetNumMaterials(); ++I) Body->SetMaterial(I, Ice);
	}
	else
	{
		for (int32 I = 0; I < ShellWas.Num() && I < Body->GetNumMaterials(); ++I) if (ShellWas[I].IsValid()) Body->SetMaterial(I, ShellWas[I].Get());
		ShellWas.Reset();
	}
}

namespace
{
	// how often his blades have glanced off a shell he has not drawn the hammer for, and off whom (LGCore::Controls::HammerDraw)
	struct FHammerDraw
	{
		LGCore::Controls::HammerDraw Rule;
		TWeakObjectPtr<ALGCharacter> Arin;
		TWeakObjectPtr<ALGEnemy> Foe;
		double DrawnAt = -9.0;  // the last time he drew it himself (world seconds; LGCore::Beat::PressUndoesDraw)
		bool bDrawing = false;  // he is drawing it himself this moment
		bool bLit = false;      // HAMMER is lit for a shell, and by nobody else
		TWeakObjectPtr<ALGCharacter> AskedBy; // HAMMER pressed in the middle of a blow or while he reels: kept for a moment
		double AskedAt = -9.0;
	};
	FHammerDraw GHammerDraw;
	constexpr float HammerDrawNearCm = 1500.f;

	// what a player does at the first Rimeshell: he found HAMMER, it was
	// drawn for him, the shell broke (each once, and the step he is at stays what it was)
	void RimeMoment(const UObject* Ctx, const TCHAR* Key)
	{
		const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
		const ALGGameMode* Mode = W ? W->GetAuthGameMode<ALGGameMode>() : nullptr;
		if (Mode && Mode->HelpPlace() == TEXT("2:rimeshell")) LGEventsRuntime::MomentReached(Mode->GetChapter(), Key);
	}
}

bool ALGEnemy::ShellTakes(const FLGHit& Hit, float& Amount)
{
	if (!Shell.Intact()) return false;
	ALGCharacter* A = Arin();
	const FVector At = Hit.Contact.IsZero() ? GetActorLocation() + FVector(0, 0, 90.f * GetActorScale3D().Z) : Hit.Contact;
	ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>();
	switch (Shell.Hit(LG::RuleWordUpper(Hit.MoveId)))
	{
	case H::EShellHit::Glance:
		// blades, chains and fire skate off: sparks and a ring, no damage, no reel, and the hint the first time
		if (FX) FX->Spawn(TEXT("guardSpark"), At, (Hit.From - At).Rotation(), 0.6f, 1.2f);
		LGAudio::Event(this, TEXT("shell.glance"), At, 0.9f, TEXT("glance"));
		// the third blade that skates off has him draw the hammer (TickHammer)
		if (A && (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain || Hit.Source == ELGSource::Heavy))
		{
			if (GHammerDraw.Arin.Get() != A) { GHammerDraw.Rule = LGCore::Controls::HammerDraw(); GHammerDraw.Arin = A; }
			const double T = GetWorld()->GetTimeSeconds();
			const ULGComboComponent* Cb = A->GetCombo();
			GHammerDraw.Rule.Glanced(T, Cb && Cb->IsAttacking() ? T - Cb->GetMoveTime() : T);
			GHammerDraw.Foe = this;
		}
		if (A && !A->bHammerHintShown)
		{
			A->bHammerHintShown = true;
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
				P->Toast(A->HasHammer() ? TEXT("Blades glance off — use the HAMMER") : TEXT("Blades glance off its shell"), ULGProgressSubsystem::FrostBlue, 4.f);
		}
		if (Shell.Glances <= 3 || (Shell.Glances % 10) == 0) UE_LOG(LogLastGod, Log, TEXT("Shell: %s glanced (%s, %d glances)"), *GetName(), *Hit.MoveId.ToString(), Shell.Glances);
		return true;
	case H::EShellHit::Chip:
		Amount *= H::ChipShare;
		if (FX) FX->Spawn(TEXT("crack"), At, (Hit.From - At).Rotation(), 0.5f, 0.8f);
		LGAudio::Event(this, TEXT("shell.crack"), At, 0.8f, TEXT("chip"));
		UE_LOG(LogLastGod, Log, TEXT("Shell: %s chipped by %s (%d left)"), *GetName(), *Hit.MoveId.ToString(), Shell.Left);
		return false;
	case H::EShellHit::Crack:
		if (FX) { FX->Spawn(TEXT("crack"), At, (Hit.From - At).Rotation(), 1.f, 1.4f); FX->SpawnHit(TEXT("Drowned"), this, At, GetActorLocation() - Hit.From, 1.f, GetActorScale3D().Z); }
		LGAudio::Event(this, TEXT("shell.crack"), At, 1.f, TEXT("crack"));
		if (A && A->GetCameraRig()) A->GetCameraRig()->AddTrauma(0.35f);
		if (ULGHitStopSubsystem* Stop = GetWorld()->GetSubsystem<ULGHitStopSubsystem>(); Stop && A) Stop->Freeze(A, this, 0.14f);
		TintShell();
		if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The shell breaks: any weapon now"), ULGProgressSubsystem::FrostBlue, 2.4f);
		UE_LOG(LogLastGod, Log, TEXT("Shell: %s cracked by %s"), *GetName(), *Hit.MoveId.ToString());
		RimeMoment(this, TEXT("rime_broken"));
		return false;
	default:
		return false;
	}
}

// ---------------- the hammer (ALGCharacter) ----------------
void ALGCharacter::SetFinisherFoe(ALGEnemy* Foe)
{
	FinisherFoe = Foe;
	FinisherFingers.Reset();
	if (Foe)
	{
		MoveInput = FVector2D::ZeroVector;
		bGuard = false;
		Combo->Interrupt();
		HammerCombo.Cancel();
		HammerBuffer.Clear();
		bHammerHeavyDown = false;
	}
}

void ALGCharacter::FinisherTouch(int32 Phase, int32 Finger, const FVector2D& At)
{
	ALGEnemy* Fin = FinisherFoe.Get();
	if (!Fin || !Fin->InFinisher()) { FinisherFingers.Remove(Finger); return; }
	if (Phase == 0) { FinisherFingers.Add(Finger, At); Fin->FinisherPress(); return; }
	const FVector2D* Start = FinisherFingers.Find(Finger);
	if (Phase == 1)
	{
		// a drag of 90 units or more from where the finger went down: the swipe (once per finger)
		if (Start && FVector2D::Distance(*Start, At) >= 90.f) { Fin->FinisherSwipe(); FinisherFingers.Add(Finger, FVector2D(1e7f, 1e7f)); }
		return;
	}
	FinisherFingers.Remove(Finger);
	Fin->FinisherRelease();
}

void ALGCharacter::BuildHammerMesh()
{
	if (HammerMesh) return;
	const H::WeaponData* W = LoadWeapons();
	if (!W) return;
	HammerData = *W;
	bHammerData = true;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, UTF8_TO_TCHAR(W->Mesh.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh) { UE_LOG(LogLastGod, Warning, TEXT("Hammer: no mesh %s"), UTF8_TO_TCHAR(W->Mesh.c_str())); return; }
	HammerMesh = NewObject<USkeletalMeshComponent>(this, TEXT("WardenHammer"));
	// (a carried prop, never part of his body: the camera's body box and head search and the arm QA skip it)
	HammerMesh->ComponentTags.Add(TEXT("LGProp"));
	HammerMesh->SetSkeletalMesh(Mesh);
	HammerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HammerMesh->SetCastShadow(false);
	// the reference pose, held by the engine: only its hammer section is drawn. (a forced ref pose keeps the skinning
	// data live and costs one cheap pose a frame.)
	HammerMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	HammerMesh->SetForceRefPose(true);
	HammerMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	HammerMesh->SetupAttachment(GetMesh(), FName(UTF8_TO_TCHAR(W->Socket.c_str())));
	HammerMesh->RegisterComponent();
	HammerMesh->RefreshBoneTransforms();
	// every section hidden but the hammer's
	TArray<FString> Others;
	for (const FName& N : HammerMesh->GetMaterialSlotNames()) if (N.ToString() != UTF8_TO_TCHAR(W->Slot.c_str())) Others.Add(N.ToString());
	if (!CVarQAHammerWhole.GetValueOnGameThread()) LG::ShowSlots(HammerMesh, Others, false);
	// the grip: the reference pose's grip bone brought to Arin's palm, then Weapons.json's offset and turn, at his scale
	const FName Grip = Mesh->GetRefSkeleton().FindBoneIndex(FName(UTF8_TO_TCHAR(W->Bone.c_str()))) != INDEX_NONE ? FName(UTF8_TO_TCHAR(W->Bone.c_str())) : FName(TEXT("hand_r"));
	// (the grip bone's reference pose in component space, walked from the reference skeleton: a component registered this
	// frame has no bone transforms yet)
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	FTransform GripRef = FTransform::Identity;
	for (int32 B = Ref.FindBoneIndex(Grip); B != INDEX_NONE; B = Ref.GetParentIndex(B)) GripRef = GripRef * Ref.GetRefBonePose()[B];
	GripRef.SetScale3D(FVector::OneVector);
	HammerGripRef = GripRef;
#if WITH_EDITOR
	// (QA: the hammer section's shape in the grip bone's frame, to set Weapons.json's rot and offset: its long axis, the
	// end its head is at, and where along it the grip bone sits)
	if (const FSkeletalMeshRenderData* RD = Mesh->GetResourceForRendering(); RD && RD->LODRenderData.Num() > 0)
	{
		const FSkeletalMeshLODRenderData& L0 = RD->LODRenderData[0];
		const TArray<FName> Slots = HammerMesh->GetMaterialSlotNames();
		TArray<FVector> P;
		for (const FSkelMeshRenderSection& Sec : L0.RenderSections)
			if (Slots.IsValidIndex(Sec.MaterialIndex) && Slots[Sec.MaterialIndex].ToString() == UTF8_TO_TCHAR(W->Slot.c_str()))
				for (uint32 V = 0; V < Sec.NumVertices; ++V)
					P.Add(GripRef.InverseTransformPosition(FVector(L0.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(Sec.BaseVertexIndex + V))));
		if (P.Num() > 0)
		{
			FBox Box(P);
			FVector Mean = FVector::ZeroVector; for (const FVector& V : P) Mean += V; Mean /= P.Num();
			// the long axis: the farthest pair through the mean
			FVector Far = P[0]; for (const FVector& V : P) if (FVector::DistSquared(V, Mean) > FVector::DistSquared(Far, Mean)) Far = V;
			FVector Far2 = P[0]; for (const FVector& V : P) if (FVector::DistSquared(V, Far) > FVector::DistSquared(Far2, Far)) Far2 = V;
			const FVector Axis = (Far2 - Far).GetSafeNormal();
			// the head: the end with more vertices in its outer fifth
			float Lo = FLT_MAX, Hi = -FLT_MAX; for (const FVector& V : P) { const float T = FVector::DotProduct(V - Far, Axis); Lo = FMath::Min(Lo, T); Hi = FMath::Max(Hi, T); }
			int32 NLo = 0, NHi = 0; for (const FVector& V : P) { const float T = (FVector::DotProduct(V - Far, Axis) - Lo) / FMath::Max(Hi - Lo, 1.f); NLo += T < 0.2f; NHi += T > 0.8f; }
			const FVector HeadDir = NHi >= NLo ? Axis : -Axis;
			const float GripAt = FVector::DotProduct(-Far, Axis); // the grip bone's place along the axis from Far
			UE_LOG(LogLastGod, Log, TEXT("Hammer shape: %d verts, box %s..%s, mean %s, length %.0f cm, head toward %s (ends %d/%d), grip %.0f cm from the Far end of %.0f"),
				P.Num(), *Box.Min.ToCompactString(), *Box.Max.ToCompactString(), *Mean.ToCompactString(), Hi - Lo, *HeadDir.ToCompactString(), NLo, NHi, GripAt, Hi - Lo);
		}
	}
#endif
	const FTransform Inv = GripRef.Inverse();
	const FTransform Tweak(FRotator(W->Rot[0], W->Rot[1], W->Rot[2]), FVector(W->Offset[0], W->Offset[1], W->Offset[2]));
	FTransform Rel = FTransform(Inv.GetRotation(), Inv.GetLocation() * W->Scale) * Tweak;
	Rel.SetScale3D(FVector(W->Scale));
	// (Arin's hand bones are scaled to a hundredth under the authored fists, which take the hands' place: a part
	// attached there at a relative scale was drawn at nothing. So the hammer keeps its own world scale, and its grip
	// offset is divided by the socket's scale each frame: PlaceHammer)
	HammerMesh->SetUsingAbsoluteScale(true);
	HammerRel = Rel;
	PlaceHammer();
	// the skin
	const ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr;
	if (const H::Skin* S = W->FindSkin(Saves ? TCHAR_TO_UTF8(*Saves->HammerSkin) : ""); S && !S->Material.empty())
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(S->Material.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet))
			HammerMesh->SetMaterialByName(FName(UTF8_TO_TCHAR(W->Slot.c_str())), M);
	HammerMesh->SetVisibility(false);
	// Veyr's leap ring, for the slam
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Ember.M_Ember"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Cube && Mat)
		for (int32 K = 0; K < HammerRingMarks; ++K)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Cube);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			C->SetupAttachment(GetRootComponent());
			C->RegisterComponent();
			C->CreateDynamicMaterialInstance(0, Mat);
			C->SetVisibility(false);
			HammerRing.Add(C);
		}
	UE_LOG(LogLastGod, Log, TEXT("Hammer: built (grip %s, scale %.2f, %d sections hidden)"), *Grip.ToString(), W->Scale, Others.Num());
}

void ALGCharacter::GrantHammer(bool bAnnounce)
{
	if (!CVarHammerFinisher.GetValueOnGameThread()) return; // (lg.HammerFinisher 0: 1.0.41's fight, and no hammer)
	const bool bNew = !bHammerOwned;
	bHammerOwned = true;
	BuildHammerMesh();
	if (ULGSaveSubsystem* Saves = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULGSaveSubsystem>() : nullptr) Saves->bHammer = true;
	const ALGGameMode* Mode = GetWorld() ? Cast<ALGGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (bAnnounce || (CVarQAHammer.GetValueOnGameThread() && Mode && Mode->IsAutomated()))
	{
		bHammerOut = true;
		if (Tethers) Tethers->SetTethersVisible(false);
		CarryHammer(-1.f);
	}
	// (v2: taken from Veyr, the title card and the lesson after his fall say what it is: StartHammerCard)
	if (bNew) UE_LOG(LogLastGod, Log, TEXT("Hammer: Arin owns the Warden's hammer (%s)"), bAnnounce ? TEXT("taken from Veyr") : TEXT("from the save"));
	if (HammerMesh)
	{
		HammerMesh->UpdateBounds();
		const FVector Hand = GetMesh()->GetSocketLocation(HammerMesh->GetAttachSocketName());
		UE_LOG(LogLastGod, Log, TEXT("Hammer: drawn %d, bounds %s +- %s, %.0f cm off the hand, scale %s, %d sections shown"), HammerMesh->IsVisible() ? 1 : 0,
			*HammerMesh->Bounds.Origin.ToCompactString(), *HammerMesh->Bounds.BoxExtent.ToCompactString(), FVector::Dist(HammerMesh->Bounds.Origin, Hand),
			*HammerMesh->GetComponentScale().ToCompactString(), HammerMesh->GetNumMaterials());
	}
}

// Where the hammer is: in his right hand while it is out (and through the finisher's grip), across his back while it is
// put away (lg.HammerBack: head up behind his right shoulder, the pommel at his left hip, flat to his back, riding his
// chest bone), not drawn before it is his. The swap carries it between the two in a fifth of a second, eased at the grip.
void ALGCharacter::CarryHammer(float Dt)
{
	if (!HammerMesh || !bHammerData) return;
	// (the scene over and the grip settled: the hammer is his like any other, so the shoulder rest engages; left set, he
	// ran with it held out to the side for the rest of the session it was won in)
	if (bHammerScene && !bHammerFinGrip && !FinisherFoe.IsValid()) bHammerScene = false;
	const bool bHand = bHammerOut || bHammerFinGrip || (bHammerScene && FinisherFoe.IsValid());
	// (laid on the floor before the shrine, in no slot: SetWeaponsLaid)
	const int32 Want = bWeaponsLaid ? 0 : bHand ? (HammerRests() ? 3 : 1) : (bHammerOwned && !FinisherFoe.IsValid() && CVarHammerBack.GetValueOnGameThread() != 0) ? 2 : 0;
	static const FName Back(TEXT("spine_05"));
	const FTransform Inv = HammerGripRef.Inverse();
	auto GripOf = [this](const FTransform& Comp) { return FTransform(HammerGripRef.GetRotation(), HammerGripRef.GetLocation() * Comp.GetScale3D()) * FTransform(Comp.GetRotation(), Comp.GetLocation()); };
	if (Want != HammerSlot)
	{
		const int32 Was = HammerSlot;
		HammerSlot = Want;
		UE_LOG(LogLastGod, Verbose, TEXT("Hammer: slot %d to %d at %.2f s"), Was, Want, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
		if (Want == 0) { HammerMesh->SetVisibility(false); HammerMoveT = -1.f; return; }
		HammerMoveT = Was != 0 && !bHammerFinGrip && Dt >= 0.f ? 0.f : -1.f;
		// between his hand and his shoulder the grip eases in his hand's frame over H::GripEase, from where it was on
		// this frame: it stays in his fist while the hand moves. (It was a lift 40% into the back swap's 0.2 s ease, 16 cm
		// up: the hammer jumped on the first frame and his hand was off the haft for two or three: r1048's hammer48c)
		bHammerMoveHand = (Was == 1 && Want == 3) || (Was == 3 && Want == 1);
		HammerGripMove = H::GripMove{};
		HammerGripMove.bToRest = Want == 3;
		bHammerRoute = false; // (to his shoulder: planned after this frame's animation, PlaceHammerAfterAnim)
		HammerMoveFrom = GripOf(HammerMesh->GetComponentTransform()).GetRelativeTransform(bHammerMoveHand ? HandFrame() : FTransform(GetActorQuat(), GetActorLocation()));
		// (to his shoulder it stays on his hand's socket until laid, so it moves with the hand the IK moves this frame:
		// placed in the hand's frame but on his chest bone, it was a frame behind the hand)
		if (!(HammerGripMove.bToRest && bHammerMoveHand && HammerMoveT >= 0.f))
			HammerMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, Want == 1 ? FName(UTF8_TO_TCHAR(HammerData.Socket.c_str())) : Back);
		HammerMesh->SetVisibility(true);
	}
	if (Want == 0) return;
	const FVector Scale = FVector(HammerSize()) * GetMesh()->GetComponentScale();
	if (Want == 1) PlaceHammer();
	else if (Want == 3)
	{
		// on his right shoulder: the haft lies over the joint, the head behind him, the grip in front of his chest
		const FReferenceSkeleton& Ref = GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
		auto At = [&Ref](FName Bone) { FTransform T = FTransform::Identity; for (int32 B = Ref.FindBoneIndex(Bone); B != INDEX_NONE; B = Ref.GetParentIndex(B)) T = T * Ref.GetRefBonePose()[B]; T.SetScale3D(FVector::OneVector); return T; };
		const FTransform Chest = At(Back);
		HammerChestUp = Chest.GetRotation().UnrotateVector(FVector::UpVector);
		const FVector Joint = At(TEXT("upperarm_r")).GetLocation();
		const float Tilt = FMath::DegreesToRadians(CVarHammerRestTilt.GetValueOnGameThread());
		// (the mesh faces +Y, his right is -X. The grip bone's +Y runs to the pommel: forward and down, and inward, so the
		// head lies out behind his right shoulder blade. Straight back and 24 degrees up it sat over his own head from
		// the gameplay camera, behind and above him: run hm3)
		const FVector Pommel = FVector(0.45f, FMath::Cos(Tilt), -FMath::Sin(Tilt)).GetSafeNormal();
		// (the grip bone is mid-haft: it sits a hand's width behind the joint, so the head hangs behind his shoulder and
		// the fist, 38 cm down the haft, comes in front of his chest)
		const FTransform Grip(FRotationMatrix::MakeFromYZ(Pommel, FVector(0.f, 0.f, 1.f)).ToQuat(), Joint + FVector(3.f, 0.f, CVarHammerRestUp.GetValueOnGameThread()) - Pommel * 8.f);
		const FTransform Rel = (FTransform(Inv.GetRotation(), Inv.GetLocation() * HammerSize()) * Grip).GetRelativeTransform(Chest);
		HammerRestRel = FTransform(Rel.GetRotation(), Rel.GetLocation());
		bHammerRestRel = true;
		// (on its way up from his hand it is still on the hand's socket: the move below places it)
		if (!(HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest))
		{
			HammerMesh->SetRelativeLocationAndRotation(Rel.GetLocation(), Rel.GetRotation());
			HammerMesh->SetWorldScale3D(Scale);
		}
	}
	else
	{
		// the grip bone's place on his back, in the mesh's own space at its reference pose, then in the chest bone's frame
		const FReferenceSkeleton& Ref = GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
		FTransform Chest = FTransform::Identity;
		for (int32 B = Ref.FindBoneIndex(Back); B != INDEX_NONE; B = Ref.GetParentIndex(B)) Chest = Chest * Ref.GetRefBonePose()[B];
		Chest.SetScale3D(FVector::OneVector);
		const float Tilt = FMath::DegreesToRadians(CVarHammerBackTilt.GetValueOnGameThread());
		const FVector Axis(-FMath::Sin(Tilt), 0.f, FMath::Cos(Tilt)); // (the mesh faces +Y: his right is -X)
		// (the head is the grip bone's -Y end: the bone's +Y runs DOWN his back to the pommel)
		const FTransform Grip(FRotationMatrix::MakeFromYX(-Axis, FVector(0.f, -1.f, 0.f)).ToQuat(), FVector(0.f, -CVarHammerBackOff.GetValueOnGameThread(), CVarHammerBackUp.GetValueOnGameThread()));
		const FTransform Rel = (FTransform(Inv.GetRotation(), Inv.GetLocation() * HammerSize()) * Grip).GetRelativeTransform(Chest);
		HammerMesh->SetRelativeLocationAndRotation(Rel.GetLocation(), Rel.GetRotation());
		HammerMesh->SetWorldScale3D(Scale);
	}
	// (to his shoulder the move is placed after this frame's animation: PlaceHammerAfterAnim)
	if (HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest) return;
	if (HammerMoveT >= 0.f && bHammerMoveHand)
	{
		const H::GripMove::Frame F = HammerGripMove.Step(Dt);
		if (F.bDone) { HammerMoveT = -1.f; return; }
		// the grip in his fist (where PlaceHammer holds it) and where it was drawn from at the switch (a 3 to 1 that cuts
		// off a 1 to 3 halfway starts from there, not from the rest)
		const FTransform Hand = HandFrame();
		const FTransform InHand = GripOf(HammerMesh->GetComponentTransform());
		const FTransform From = HammerMoveFrom * Hand;
		// turned about his FIST, not the grip bone 38 cm down the haft (turned there, the haft swung out of his hand)
		const FVector Arm = InHand.InverseTransformPosition(Hand.GetLocation());
		auto Core = [](const FTransform& T) { const FQuat Q = T.GetRotation(); const FVector L = T.GetLocation(); return H::Pose{ H::Quat{ Q.X, Q.Y, Q.Z, Q.W }, LGCore::Vec3{ L.X, L.Y, L.Z } }; };
		const H::Pose P = H::TurnAboutFist(Core(From), Core(InHand), LGCore::Vec3{ Arm.X, Arm.Y, Arm.Z }, F.Rot, F.Pos);
		const FTransform Now(FQuat(P.Rot.X, P.Rot.Y, P.Rot.Z, P.Rot.W), FVector(P.Pos.X, P.Pos.Y, P.Pos.Z));
		const FTransform Comp = FTransform(Inv.GetRotation(), Inv.GetLocation() * Scale) * Now;
		HammerMesh->SetWorldLocationAndRotation(Comp.GetLocation(), Comp.GetRotation());
		return;
	}
	if (HammerMoveT >= 0.f)
	{
		HammerMoveT += FMath::Max(0.f, Dt);
		const float U = FMath::Clamp(HammerMoveT / 0.2f, 0.f, 1.f);
		if (U >= 1.f) { HammerMoveT = -1.f; return; }
		const FTransform To = GripOf(HammerMesh->GetComponentTransform());
		const FTransform From = HammerMoveFrom * FTransform(GetActorQuat(), GetActorLocation());
		const float W = FMath::SmoothStep(0.f, 1.f, U);
		const FTransform Now(FQuat::Slerp(From.GetRotation(), To.GetRotation(), W), FMath::Lerp(From.GetLocation(), To.GetLocation(), W) + FVector(0.f, 0.f, 16.f * FMath::Sin(PI * U)));
		const FTransform Comp = FTransform(Inv.GetRotation(), Inv.GetLocation() * Scale) * Now;
		HammerMesh->SetWorldLocationAndRotation(Comp.GetLocation(), Comp.GetRotation());
	}
}

void ALGCharacter::PlaceHammerAfterAnim(float Dt)
{
	if (!HammerMesh || !bHammerData || HammerSlot != 3 || HammerMoveT < 0.f || !bHammerMoveHand || !HammerGripMove.bToRest || !bHammerRestRel) return;
	static const FName Back(TEXT("spine_05"));
	const FVector Scale = FVector(HammerSize()) * GetMesh()->GetComponentScale();
	const FTransform Inv = HammerGripRef.Inverse();
	auto GripOf = [this](const FTransform& Comp) { return FTransform(HammerGripRef.GetRotation(), HammerGripRef.GetLocation() * Comp.GetScale3D()) * FTransform(Comp.GetRotation(), Comp.GetLocation()); };
	auto ToCore = [](const FQuat& Q) { return H::Quat{ Q.X, Q.Y, Q.Z, Q.W }; };
	[[maybe_unused]] const bool bQA = !UE_BUILD_SHIPPING && CVarQAHammerTaps.GetValueOnGameThread() != 0;
	const H::GripMove::Frame F = HammerGripMove.Step(Dt);
	if (F.bDone)
	{
		// the hand is on the rest's haft: laid there, on his chest bone
		HammerMoveT = -1.f;
		bHammerRoute = false;
		HammerMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, Back);
		HammerMesh->SetRelativeLocationAndRotation(HammerRestRel.GetLocation(), HammerRestRel.GetRotation());
		HammerMesh->SetWorldScale3D(Scale);
#if !UE_BUILD_SHIPPING
		if (bQA)
		{
			// (the jump at the lay, in his chest's frame: from the last frame's placement to the rest)
			const FTransform ChestT = GetMesh()->GetSocketTransform(Back);
			const FTransform Laid = GripOf(HammerMesh->GetComponentTransform());
			const FQuat LaidC = ChestT.GetRotation().Inverse() * Laid.GetRotation();
			UE_LOG(LogLastGod, Log, TEXT("HammerRest: laid after %.2f s, jump %.1f cm %.1f deg (chest frame)"), HammerGripMove.T, FVector::Dist(ChestT.GetRotation().UnrotateVector(Laid.GetLocation() - ChestT.GetLocation()), HammerPrevGripC),
				FMath::RadiansToDegrees(H::TurnBetween(ToCore(LaidC), HammerPrevTurn)));
		}
#endif
		return;
	}
	const FTransform ChestT = GetMesh()->GetSocketTransform(Back);
	const FQuat Chest = ChestT.GetRotation();
	const FTransform Hand = HandFrame();
	const LGCore::Vec3 Up{ HammerChestUp.X, HammerChestUp.Y, HammerChestUp.Z };
	if (!bHammerRoute)
	{
		// the switch frame, after the animation: where the hammer is (in his fist, or where a cut-off move left it), in
		// his chest's frame, and his fist's place on the haft (as PlaceHammer holds it)
		const FTransform Start = GripOf(HammerMesh->GetComponentTransform());
		PlaceHammer();
		HammerArm = GripOf(HammerMesh->GetComponentTransform()).InverseTransformPosition(Hand.GetLocation());
		HammerRouteOff = Chest.UnrotateVector(Start.TransformPosition(HammerArm) - Hand.GetLocation());
		const FQuat FromC = Chest.Inverse() * Start.GetRotation(), ToC = Chest.Inverse() * GripOf(HammerRestWorld()).GetRotation();
		HammerRoute = H::PlanChestRoute(ToCore(FromC), ToCore(ToC), Up);
		HammerGripMove.Rise = HammerRoute.Time;
		bHammerRoute = true;
		HammerPrevTurn = HammerRoute.From;
		HammerPrevRot = Start.GetRotation();
		HammerPrevGripC = Chest.UnrotateVector(Start.GetLocation() - ChestT.GetLocation());
#if !UE_BUILD_SHIPPING
		if (bQA)
			UE_LOG(LogLastGod, Log, TEXT("HammerRest: plan head %.3f to %.3f, swing %.0f deg%s, twist %.0f deg, %.2f s; from %.4f %.4f %.4f %.4f to %.4f %.4f %.4f %.4f up %.3f %.3f %.3f; speed %.0f, fist off %.1f cm"),
				H::HeadHeight(HammerRoute.From, Up), H::HeadHeight(HammerRoute.To, Up), FMath::RadiansToDegrees(HammerRoute.Swing), HammerRoute.bOver ? TEXT(" (over the top)") : TEXT(""), FMath::RadiansToDegrees(HammerRoute.Twist), HammerRoute.Time,
				FromC.X, FromC.Y, FromC.Z, FromC.W, ToC.X, ToC.Y, ToC.Z, ToC.W, Up.X, Up.Y, Up.Z, GetVelocity().Size2D(), HammerRouteOff.Size());
#endif
	}
	// the haft turned along its route in his chest's frame, about his fist (where the IK has his hand this frame)
	const H::Quat Turn = H::ChestTurnAt(HammerRoute, F.Rot);
	const FQuat Rot = Chest * FQuat(Turn.X, Turn.Y, Turn.Z, Turn.W);
	// (his fist's point on the haft: at his hand, a cut-off move's offset eased away; once turned it slides onto the
	// rest's own fist point, where the IK holds his hand, so laying it moves nothing)
	const FVector RestFist = GripOf(HammerRestWorld()).TransformPosition(HammerArm);
	const FVector Fist = FMath::Lerp(Hand.GetLocation() + Chest.RotateVector(HammerRouteOff) * (1.f - F.Rot), RestFist, F.Pos);
	const FTransform Now(Rot, Fist - Rot.RotateVector(HammerArm));
	const FTransform Comp = FTransform(Inv.GetRotation(), Inv.GetLocation() * Scale) * Now;
	HammerMesh->SetWorldLocationAndRotation(Comp.GetLocation(), Comp.GetRotation());
#if !UE_BUILD_SHIPPING
	if (bQA)
	{
		const FVector GripC = Chest.UnrotateVector(Now.GetLocation() - ChestT.GetLocation());
		// (his knuckle line, index to little finger, against the haft's: the in-hand grip's own angle on the switch frame)
		float Knuckles = -1.f;
		if (GetMesh()->GetBoneIndex(TEXT("index_01_r")) != INDEX_NONE && GetMesh()->GetBoneIndex(TEXT("pinky_01_r")) != INDEX_NONE)
		{
			const FVector K = (GetMesh()->GetBoneLocation(TEXT("pinky_01_r")) - GetMesh()->GetBoneLocation(TEXT("index_01_r"))).GetSafeNormal();
			Knuckles = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.f, FMath::Abs(FVector::DotProduct(K, Rot.RotateVector(FVector(0.f, 1.f, 0.f)))))));
		}
		UE_LOG(LogLastGod, Log, TEXT("HammerRest: move %.3f s blend %.3f slide %.3f head %.3f chest %.3f world, left %.1f deg, step %.1f deg chest %.1f deg world %.1f cm chest, hand to rest fist %.1f cm, haft off fist %.1f cm, knuckles %.0f deg off the haft"), HammerGripMove.T, F.Rot, F.Pos,
			H::HeadHeight(Turn, Up), Rot.RotateVector(FVector(0.f, -1.f, 0.f)).Z, FMath::RadiansToDegrees(H::TurnBetween(Turn, HammerRoute.To)), FMath::RadiansToDegrees(H::TurnBetween(Turn, HammerPrevTurn)),
			FMath::RadiansToDegrees(Rot.AngularDistance(HammerPrevRot)), FVector::Dist(GripC, HammerPrevGripC), FVector::Dist(Hand.GetLocation(), RestFist), FVector::Dist(Fist, Hand.GetLocation()), Knuckles);
		HammerPrevGripC = GripC;
	}
#endif
	HammerPrevTurn = Turn;
	HammerPrevRot = Rot;
}

bool ALGCharacter::HammerMovePommel(float Dt, FVector& Pommel) const
{
	if (!(HammerMesh && HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest && bHammerRoute)) return false;
	const float U = FMath::Clamp((HammerGripMove.T + FMath::Max(0.f, Dt)) / FMath::Max(HammerGripMove.Rise, 1e-3f), 0.f, 1.f);
	const H::Quat Q = H::ChestTurnAt(HammerRoute, U * U * (3.f - 2.f * U));
	Pommel = (GetMesh()->GetSocketQuaternion(TEXT("spine_05")) * FQuat(Q.X, Q.Y, Q.Z, Q.W)).RotateVector(FVector(0.f, 1.f, 0.f));
	return true;
}

float ALGCharacter::HammerCarryRise() const
{
	return HammerMoveT >= 0.f && bHammerMoveHand && HammerGripMove.bToRest ? HammerGripMove.Rise : H::RestRise;
}

FTransform ALGCharacter::HammerRestWorld() const
{
	// (as the attachment puts it: his chest bone's world transform, scale and all, over the rest's place on it)
	const FTransform Chest = GetMesh()->GetSocketTransform(TEXT("spine_05"));
	return FTransform(Chest.GetRotation() * HammerRestRel.GetRotation(), Chest.TransformPosition(HammerRestRel.GetLocation()), FVector(HammerSize()) * GetMesh()->GetComponentScale());
}

FTransform ALGCharacter::HandFrame() const
{
	// (his hand's socket, unscaled: the hand bone carries a hundredth's scale)
	const FName Socket(UTF8_TO_TCHAR(HammerData.Socket.c_str()));
	return FTransform(GetMesh()->GetSocketQuaternion(Socket), GetMesh()->GetSocketLocation(Socket));
}

bool ALGCharacter::HammerRests() const
{
	if (CVarHammerRest.GetValueOnGameThread() == 0 || !bHammerOut || bHammerFinGrip || bHammerScene || FinisherFoe.IsValid() || bCinematic) return false;
	if (HammerCombo.Busy() || HammerCombo.bCharging || (Combo && Combo->GetCurrentMove())) return false;
	// ticked once a frame in TickHammer (H::Carry). It came down the tick his hands were free and went up the tick
	// a hit came: in one frame each, every few seconds of a fight
	return bHammerResting;
}

bool ALGCharacter::HammerRestGrip(FVector& Wrist, FVector& Pommel) const
{
	if (HammerSlot != 3 || !HammerMesh || !bHammerRestRel) return false;
	// his fist's place on the haft: where the hand's socket would be were the hammer in it.  on the haft as it LIES at rest (its place on his chest bone now), not as drawn this frame: on the way up the hammer
	// is still in his fist (H::GripMove), and aimed at the hammer the IK chased it and the hand trailed off the haft
	const FTransform G = HammerMesh->GetSocketTransform(TEXT("weapon_r"), RTS_Component) * HammerRestWorld();
	Pommel = G.GetUnitAxis(EAxis::Y);
	Wrist = G.GetLocation() - Pommel * (HammerData.Offset[1] * H::FightGrip(HammerFight) * GetMesh()->GetComponentScale().Z);
	return true;
}

void ALGCharacter::ToggleHammer()
{
	if (bHammerOwned && !bHammerOut && !FinisherFoe.IsValid() && (StaggerLeft > 0.f || Combo->IsAttacking())) { GHammerDraw.AskedBy = this; GHammerDraw.AskedAt = GetWorld()->GetTimeSeconds(); }
	if (!bHammerOwned || !IsFreeToAttack() || Combo->IsAttacking() || HammerCombo.Busy() || FinisherFoe.IsValid()) return;
	// he understood just as Arin drew it for him: his press comes a moment late and does not put it away again
	const double T = GetWorld()->GetTimeSeconds();
	if (GHammerDraw.Arin.Get() == this && LGCore::Beat::PressUndoesDraw(bHammerOut, T, GHammerDraw.DrawnAt)) { UE_LOG(LogLastGod, Log, TEXT("Hammer: stays out (drawn for him %.2f s ago)"), T - GHammerDraw.DrawnAt); return; }
	bHammerOut = !bHammerOut;
	if (bHammerOut) RimeMoment(this, GHammerDraw.bDrawing ? TEXT("rime_auto") : TEXT("rime_hammer"));
	HammerBuffer.Clear();
	CarryHammer(0.f);
	if (Tethers) Tethers->SetTethersVisible(!bHammerOut && bTethersUnlocked);
	LGAudio::Event(this, TEXT("ui.weapon_swap"), GetActorLocation(), 1.f);
	Note(bHammerOut ? TEXT("hammer_out") : TEXT("hammer_away"));
	UE_LOG(LogLastGod, Log, TEXT("Hammer: %s"), bHammerOut ? TEXT("out") : TEXT("away (the chains)"));
}

void ALGCharacter::PlaceHammer()
{
	if (!HammerMesh || !bHammerData) return;
	const FName Socket = HammerMesh->GetAttachSocketName();
	const FVector Body = GetMesh()->GetComponentScale();
	const FVector Hand = GetMesh()->GetSocketTransform(Socket).GetScale3D();
	auto Safe = [](double V) { return FMath::Abs(V) < 1e-4 ? 1e-4 : V; };
	// the offset as meant in a hand at the body's own scale, brought into the hand's real (scaled) space
	const FVector HandInv(1.0 / Safe(Hand.X), 1.0 / Safe(Hand.Y), 1.0 / Safe(Hand.Z));
	FQuat Rot = HammerRel.GetRotation();
	FVector Scale = FVector(HammerSize()) * Body;
	FVector At = HammerRel.GetLocation() * Body;
	// (at the fight's size, held nearer the head: the grip bone H::FightGrip of the way up from his fist)
	if (HammerFight > 0.f) At = (At + Rot.RotateVector(HammerGripRef.GetLocation() * HammerData.Scale * Body)) * H::FightGrip(HammerFight) - Rot.RotateVector(HammerGripRef.GetLocation() * Scale);
	FVector Loc = At * HandInv;
	// v3: held where Veyr's was at the swap (an unscaled hand's frame), at his size; in the rip eased to the fight's
	if (bHammerFinGrip)
	{
		// (eased at the GRIP, not at the component's origin: the origin is the body's root, two metres from the haft at
		// his size, and easing there threw the hammer off Arin's hand halfway through)
		const float W = HammerSettleT >= 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(HammerSettleT / HammerSettle, 0.f, 1.f)) : 0.f;
		const FVector G0 = HammerGripRef.GetLocation();
		const FVector FinScale(HammerFinScale > 0.f ? HammerFinScale : HammerData.Scale * Body.Z);
		const FVector GripFin = HammerFinRel.GetLocation() + HammerFinRel.GetRotation().RotateVector(G0 * FinScale);
		const FVector GripOwn = At + Rot.RotateVector(G0 * Scale);
		Rot = FQuat::Slerp(HammerFinRel.GetRotation(), Rot, W);
		Scale = FMath::Lerp(FinScale, Scale, W);
		Loc = (FMath::Lerp(GripFin, GripOwn, W) - Rot.RotateVector(G0 * Scale)) * HandInv;
		if (W >= 1.f) { bHammerFinGrip = false; HammerSettleT = -1.f; }
	}
	HammerMesh->SetRelativeLocationAndRotation(Loc, Rot);
	HammerMesh->SetWorldScale3D(Scale);
}

float ALGCharacter::HammerGripL() const
{
	// (eased with the size, as PlaceHammer does: from Veyr's hammer to the fight's)
	const float W = !bHammerFinGrip ? 1.f : HammerSettleT >= 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(HammerSettleT / HammerSettle, 0.f, 1.f)) : 0.f;
	return FMath::Lerp(H::V3ArinOwnGripL, H::OwnGripL(-HammerData.Offset[1], HammerData.Scale, HammerFight), W);
}

bool ALGCharacter::HammerYieldsTo(FName Action, bool bPressed)
{
	static const FName Chain[] = { TEXT("IA_Pull"), TEXT("IA_Use"), TEXT("IA_Tether"), TEXT("IA_Fury"), TEXT("IA_Surge") };
	bool bChain = false;
	for (const FName& C : Chain) bChain |= Action == C;
	if (!bChain || !bHammerOut) return true;
	if (!bPressed) return false;
	const ALGGameMode* Mode = GetWorld() ? Cast<ALGGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (CVarQAHammer.GetValueOnGameThread() && Mode && Mode->IsAutomated()) return false;
	// v2: a chain move always stows the hammer and goes on, in the air or mid-swing too
	HammerCombo.Cancel();
	HammerBuffer.Clear();
	bHammerHeavyDown = false;
	bHammerOut = false;
	CarryHammer(0.f);
	if (Tethers) Tethers->SetTethersVisible(bTethersUnlocked);
	Note(TEXT("hammer_away"));
	UE_LOG(LogLastGod, Log, TEXT("Hammer: away for %s"), *Action.ToString());
	return true;
}

void ALGCharacter::HammerSwing(const TCHAR* Clip, float Seconds)
{
	// (Seconds is the blow's played length, H::Blow::Total, its keyed length over its Rate, so Arin's own clip runs
	// at 1.25 for the side swings and 1.2 for the overhead blow, and lands on the core's HitAt. A queued blow starts on the
	// last one's recovery, H::ChainAt, and blends in over 0.1 s: LGAnim's Blends)
	const FString Own = FString(Clip) + TEXT("b");
	if (!CVarHammerSwings.GetValueOnGameThread() || LGAnim::Play(this, FName(*Own), Seconds) <= 0.f) LGAnim::Play(this, Clip, Seconds);
	LGAudio::Event(this, TEXT("hammer.whoosh"), GetActorLocation(), 1.f, FString(Clip));
	// (a step into the blow: heavy, short. Along the ground: LaunchCharacter took his feet off it for a frame, and the
	// fall's pose and then the landing's clip replaced every swing one frame in, run hm2: jump_air at +0.03 s, jump_land_soft
	// at +0.07 s, the stance at the strike. The borrowed sword clips went the same way in v2)
	if (UCharacterMovementComponent* Move = GetCharacterMovement(); Move && Move->IsMovingOnGround())
		Move->Velocity = GetActorForwardVector().GetSafeNormal2D() * 180.f;
}

void ALGCharacter::HammerInput(bool bLight, bool bPressed)
{
	if (!bLight) bHammerHeavyHeld = bPressed;
	HammerCombo.bString4 = CVarHammerString.GetValueOnGameThread() != 0;
	const bool bFree = IsFreeToAttack();
	// a press he cannot act on now waits for his first free tick (H::AttackBuffer, served in TickHammer); one he
	// can act on is the latest, so an older one waiting goes
	if (bPressed) { if (bFree || CVarAttackBuffer.GetValueOnGameThread() <= 0.f) HammerBuffer.Clear(); else HammerBuffer.Push(bLight); }
	else HammerBuffer.Release(bLight);
#if !UE_BUILD_SHIPPING
	const int32 Step0 = HammerCombo.Step;
	const bool bQueued0 = HammerCombo.bQueued;
	ON_SCOPE_EXIT
	{
		if (CVarQAHammerTaps.GetValueOnGameThread())
			UE_LOG(LogLastGod, Log, TEXT("HammerTap: %s %s%s step %d->%d T %.2f queued %d->%d"), bLight ? TEXT("LIGHT") : TEXT("HEAVY"), bPressed ? TEXT("press") : TEXT("release"),
				bPressed && !bFree ? *FString::Printf(TEXT(" BUFFERED (not free: %s)"), *HammerNotFreeWhy()) : TEXT(""), Step0, HammerCombo.Step, HammerCombo.T, bQueued0 ? 1 : 0, HammerCombo.bQueued ? 1 : 0);
	};
#endif
	if (!bFree && bPressed) return;
	H::EAct Act = H::EAct::None;
	if (bLight) { if (bPressed) Act = HammerCombo.Light(); }
	else if (bPressed) { HammerCombo.HeavyDown(); bHammerHeavyDown = true; }
	else if (bHammerHeavyDown)
	{
		bHammerHeavyDown = false;
		// (QA: a bot taps HEAVY; under lg.QAHammer every other tap counts as held, so its runs show the slam)
		const ALGGameMode* Mode = GetWorld() ? Cast<ALGGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
		if (CVarQAHammer.GetValueOnGameThread() && Mode && Mode->IsAutomated() && (++HammerQATaps % 2) == 0) HammerCombo.Charge = H::ChargeNeed;
		Act = HammerCombo.HeavyUp();
	}
	PlayHammerAct(Act, bLight ? TEXT("light") : TEXT("heavy"));
}

void ALGCharacter::PlayHammerAct(LGCore::Hammer::EAct Act, const TCHAR* Why)
{
	// every blow of the string has its own clip (HM1, HM2, HM3, the slam), from a press, the buffer or the queue
	static const char* Ids[] = { "", "HM1", "HM2", "HM3", "HMS" };
	const int32 Ix = Act == H::EAct::Swing1 ? 1 : Act == H::EAct::Swing2 ? 2 : Act == H::EAct::Swing3 ? 3 : Act == H::EAct::Slam ? 4 : 0;
	if (Ix == 0) return;
	HammerSwing(UTF8_TO_TCHAR(Ids[Ix]), H::Find(Ids[Ix])->Total);
	if (Ix == 4) Note(TEXT("hammer_slam"));
	// QA: the string as played (Tools/hammer_gate.py: distinct blows a string, the longest string, the DPS)
	if (CVarQAHammer.GetValueOnGameThread() || CVarQAHammerTaps.GetValueOnGameThread())
		UE_LOG(LogLastGod, Log, TEXT("HammerChain: blow %s step %d at %.2f s (%s)"), UTF8_TO_TCHAR(Ids[Ix]), Ix, GetWorld()->GetTimeSeconds(), Why);
}

void ALGCharacter::TickHammer(float Dt)
{
	if (HammerRingLeft > 0.f)
	{
		HammerRingLeft -= Dt;
		const float Glow = FMath::Clamp(HammerRingLeft / 0.6f, 0.f, 1.f);
		for (int32 K = 0; K < HammerRing.Num(); ++K)
		{
			UStaticMeshComponent* C = HammerRing[K];
			if (!C) continue;
			if (Glow <= 0.f) { C->SetVisibility(false); continue; }
			const float Ang = 360.f * K / HammerRing.Num();
			const float R = H::Find("HMS")->ReachM * 100.f * (0.6f + 0.4f * (1.f - Glow));
			C->SetWorldLocationAndRotation(HammerRingAt + FRotator(0.f, Ang, 0.f).Vector() * R + FVector(0, 0, 3.f), FRotator(0.f, Ang + 90.f, 0.f));
			C->SetWorldScale3D(FVector(0.55f, 0.12f, 0.03f));
			if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0))) Mid->SetVectorParameterValue(TEXT("Ember"), HammerRed * (2.f + 6.f * Glow));
			C->SetVisibility(true);
		}
	}
#if WITH_EDITOR
	// (QA: what the drawn hammer really is, 2 s after it came out)
	if (HammerMesh && bHammerOut && HammerProbeAt >= 0.f && (HammerProbeAt += Dt) > 2.f)
	{
		HammerProbeAt = -1.f;
		const int32 Grip = HammerMesh->GetBoneIndex(FName(UTF8_TO_TCHAR(HammerData.Bone.c_str())));
		const FVector GripW = Grip != INDEX_NONE ? HammerMesh->GetBoneLocation(HammerMesh->GetBoneName(Grip)) : FVector::ZeroVector;
		const FVector Hand = GetMesh()->GetSocketLocation(TEXT("hand_r"));
		const TArray<FName> Slots = HammerMesh->GetMaterialSlotNames();
		const int32 M = Slots.IndexOfByKey(FName(UTF8_TO_TCHAR(HammerData.Slot.c_str())));
		const FSkeletalMeshRenderData* RD = HammerMesh->GetSkeletalMeshRenderData();
		FString Lods;
		if (RD) for (int32 L = 0; L < RD->LODRenderData.Num(); ++L)
			for (int32 I = 0; I < RD->LODRenderData[L].RenderSections.Num(); ++I)
				if (RD->LODRenderData[L].RenderSections[I].MaterialIndex == M) Lods += FString::Printf(TEXT(" L%d/s%d %s"), L, I, RD->LODRenderData[L].RenderSections[I].bDisabled ? TEXT("disabled") : TEXT("on"));
		UMaterialInterface* Mat = HammerMesh->GetMaterial(M);
		UE_LOG(LogLastGod, Log, TEXT("Hammer probe: visible %d registered %d, bones %d, grip bone %.0f cm off the hand (at %s, hand %s, comp %s)"),
			HammerMesh->IsVisible() ? 1 : 0, HammerMesh->IsRegistered() ? 1 : 0, HammerMesh->GetNumBones(), FVector::Dist(GripW, Hand), *GripW.ToCompactString(), *Hand.ToCompactString(), *HammerMesh->GetComponentLocation().ToCompactString());
		UE_LOG(LogLastGod, Log, TEXT("Hammer probe: world scale %s, hand_r socket scale %s, lowerarm_r %s"), *HammerMesh->GetComponentScale().ToCompactString(),
			*GetMesh()->GetSocketTransform(TEXT("hand_r")).GetScale3D().ToCompactString(), *GetMesh()->GetSocketTransform(TEXT("lowerarm_r")).GetScale3D().ToCompactString());
		UE_LOG(LogLastGod, Log, TEXT("Hammer probe: LOD %d of %d, slot %d [%s], material %s, ref pose forced %d, anim %s"),
			HammerMesh->GetPredictedLODLevel(), RD ? RD->LODRenderData.Num() : -1, M, *Lods, Mat ? *Mat->GetPathName() : TEXT("none"), HammerMesh->bForceRefpose ? 1 : 0, HammerMesh->GetAnimInstance() ? TEXT("yes") : TEXT("none"));
	}
#endif
	if (HammerSettleT >= 0.f) HammerSettleT += Dt;
	// the scene over, the rest of the way down to his own size as he shoulders it, never in his fist (H::FightSizeEases)
	if (HammerFight > 0.f && H::FightSizeEases(bHammerFinGrip || bHammerScene || FinisherFoe.IsValid(), HammerSlot))
	{
		const float Was = H::FightGrip(HammerFight);
		HammerFight = HammerSlot == 0 ? 0.f : FMath::Max(0.f, HammerFight - Dt / H::V3ShoulderSeconds);
		HammerArm *= H::FightGrip(HammerFight) / Was; // (his fist's place on the haft, for the move to his shoulder under way)
		if (HammerFight <= 0.f) UE_LOG(LogLastGod, Log, TEXT("Hammer: his own size again (slot %d)"), HammerSlot);
	}
	// whether the drawn hammer rests on his shoulder this tick (H::Carry: in his hand through a string and 0.5 s
	// after it, where it is through a stagger)
	// (the buffered press first: one that fires makes the string busy before the carry is decided, as a direct press does.
	// The hold counts only while the hammer is out: put away, a chains move left it in his hand on the next draw)
	TickHammerBuffer(Dt);
	if (!bHammerOut) HammerCarry = H::Carry{};
	bHammerResting = HammerCarry.Rests(Dt, bHammerOut && (HammerCombo.Busy() || HammerCombo.bCharging || (Combo && Combo->GetCurrentMove())),
		StaggerLeft > 0.f && !Health->IsDead(), IsFreeToAttack() && !IsGuarding(), bHammerResting);
	CarryHammer(Dt);
#if !UE_BUILD_SHIPPING
	// QA (-devAnimLog with the hammer out): where the head points off his facing and whether his left hand is on the haft
	if (static const bool bSwingLog = FParse::Param(LGLaunch::Line(), TEXT("devAnimLog")); bSwingLog && bHammerOut && HammerMesh && !FinisherFoe.IsValid())
	{
		const FTransform G = HammerMesh->GetSocketTransform(TEXT("weapon_r"));
		const FVector Head = -G.GetUnitAxis(EAxis::Y), F = GetActorForwardVector(), R = GetActorRightVector();
		const FVector L = GetMesh()->GetSocketLocation(TEXT("hand_l")) - G.GetLocation();
		UE_LOG(LogLastGod, Log, TEXT("SwingLog %.2f s: slot %d step %d T %.2f; head az %.0f (left of forward) el %.0f; left hand %.0f cm off the haft; grip %d scene %d cinematic %d free %d guard %d"), GetWorld()->GetTimeSeconds(), HammerSlot, HammerCombo.Step, HammerCombo.T,
			FMath::RadiansToDegrees(FMath::Atan2(-(Head | R), Head | F)), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Head.Z, -1.0, 1.0))), (L - G.GetUnitAxis(EAxis::Y) * (L | G.GetUnitAxis(EAxis::Y))).Size(),
			bHammerFinGrip ? 1 : 0, bHammerScene ? 1 : 0, bCinematic ? 1 : 0, IsFreeToAttack() ? 1 : 0, IsGuarding() ? 1 : 0);
	}
#endif
	TickHammerCard(Dt);
	// his kept press: the hammer comes as soon as the blow could be cut by a guard, so the blade is seen to glance first
	if (GHammerDraw.AskedBy.Get() == this)
	{
		const double Age = GetWorld()->GetTimeSeconds() - GHammerDraw.AskedAt;
		bool bPressWaited = false;
		if (bHammerOut || Age < 0.0 || Age > LGCore::Beat::HammerKeptSeconds) GHammerDraw.AskedBy.Reset();
		else if (!bCinematic && !bMenuOpen && !bSheathed && !FinisherFoe.IsValid() && IsFreeToAttack() && Combo->HandOver(LGCore::ECancel::Block, bPressWaited))
		{
			GHammerDraw.AskedBy.Reset();
			ToggleHammer();
			if (bHammerOut && bPressWaited) HammerBuffer.Push(true);
		}
	}
	// three blades off a shell and the hammer still on his back: he draws it himself as soon as he is free. A blow
	// still playing is cut only from where a guard could cut it, so nobody has to stop pressing ATTACK for it
	if (GHammerDraw.Arin.Get() == this)
	{
		const ALGEnemy* Shelled = GHammerDraw.Foe.Get();
		const bool bStands = Shelled && !Shelled->IsDead() && Shelled->IsShelled() && FVector::Dist2D(Shelled->GetActorLocation(), GetActorLocation()) < HammerDrawNearCm;
		const bool bMayAct = !bCinematic && !bMenuOpen && !bSheathed && !FinisherFoe.IsValid() && IsFreeToAttack() && !IsGuarding() && IsGrounded();
		bool bWaited = false;
		if (GHammerDraw.Rule.Tick(GetWorld()->GetTimeSeconds(), bHammerOwned, bHammerOut, bStands, bMayAct) && Combo->HandOver(LGCore::ECancel::Block, bWaited))
		{
			GHammerDraw.bDrawing = true;
			ToggleHammer();
			GHammerDraw.bDrawing = false;
			if (bHammerOut) GHammerDraw.DrawnAt = GetWorld()->GetTimeSeconds();
			// (a player who taps fast has a press waiting: it is the hammer's first blow, on the next tick. The chains kept it, and
			// swung once more, unseen, with the hammer in his hands)
			if (bHammerOut && bWaited) HammerBuffer.Push(true);
			if (bHammerOut)
				if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("The HAMMER is out: it cracks the shell"), ULGProgressSubsystem::FrostBlue, 4.f);
		}
	}
	if (!bHammerOut || FinisherFoe.IsValid()) return;
	const H::EAct Act = HammerCombo.Tick(Dt);
	if (Act == H::EAct::Strike) HammerStrike();
	else PlayHammerAct(Act, TEXT("queue"));
	// v2: a hammer blow carries through a hit (the heavy weapon's armour: Arin still takes the damage); a roll or his
	// fall drops the string.
	if (HammerCombo.Busy() && (DodgeLeft > 0.f || Health->IsDead())) HammerCombo.Cancel();
}

void ALGCharacter::TickHammerBuffer(float Dt)
{
	if (!HammerBuffer.Has()) return;
	H::AttackBuffer::Gate G;
	G.bFree = IsFreeToAttack();
	G.bHeavyHeld = bHammerHeavyHeld;
	// (gone, never fired later: his death, a finisher (its grip too), a scene, the hammer put away or swapped for the chains)
	G.bVoid = Health->IsDead() || FinisherFoe.IsValid() || bHammerFinGrip || bCinematic || !bHammerOut;
	const bool bLight = HammerBuffer.Press == H::AttackBuffer::EPress::Light, bTap = HammerBuffer.bTap;
	const float Age = HammerBuffer.Age;
	const int32 Step0 = HammerCombo.Step;
	const bool bQueued0 = HammerCombo.bQueued, bCharging0 = HammerCombo.bCharging;
	const float Life = FMath::Max(0.f, CVarAttackBuffer.GetValueOnGameThread());
	const bool bExpired = !G.bVoid && Age > Life; // (Serve's own test: past its life on this tick, free or not)
	const H::EAct Act = HammerBuffer.Serve(HammerCombo, Dt, Life, G);
	if (HammerBuffer.Has()) return;
	const bool bFired = Act != H::EAct::None || HammerCombo.bQueued != bQueued0 || HammerCombo.bCharging != bCharging0;
	if (HammerCombo.bCharging != bCharging0) bHammerHeavyDown = true; // (its let-go is the charge's own, below in HammerInput)
	PlayHammerAct(Act, bLight ? TEXT("buffer") : TEXT("buffer-heavy"));
#if !UE_BUILD_SHIPPING
	if (CVarQAHammerTaps.GetValueOnGameThread())
		UE_LOG(LogLastGod, Log, TEXT("HammerTap: buffered %s %s after %.2f s%s step %d->%d queued %d->%d charging %d"), bLight ? TEXT("LIGHT") : bTap ? TEXT("HEAVY-tap") : TEXT("HEAVY"), bFired ? TEXT("FIRED") : TEXT("LOST"), Age,
			bFired ? TEXT("") : *FString::Printf(TEXT(" (%s)"), G.bVoid ? TEXT("void") : !bExpired ? TEXT("tap mid-string") : !G.bFree ? *FString::Printf(TEXT("expired, not free: %s"), *HammerNotFreeWhy()) : Step0 != 0 ? TEXT("expired, waiting for the string's end") : TEXT("expired on his first free tick")),
			Step0, HammerCombo.Step, bQueued0 ? 1 : 0, HammerCombo.bQueued ? 1 : 0, HammerCombo.bCharging ? 1 : 0);
#else
	(void)bFired; (void)bLight; (void)bTap; (void)Age; (void)Step0; (void)bExpired;
#endif
}

FString ALGCharacter::HammerNotFreeWhy() const
{
	return FString::Printf(TEXT("dead %d stagger %.2f dodge %.2f cast %.2f roar %.2f takeoff %.2f zip %.2f sidestep %.2f landing %.2f%s"), Health->IsDead() ? 1 : 0, StaggerLeft, DodgeLeft, CastLeft,
		RoarLeft, Takeoff, ZipLeft, SidestepTime, LandingLeft, bHardLanding ? TEXT(" hard") : TEXT(""));
}

void ALGCharacter::HammerStrike()
{
	const H::Blow* B = HammerCombo.Current();
	if (!B) return;
	const FVector At = GetActorLocation();
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	int32 Struck = 0;
	for (TActorIterator<ALGEnemy> It(GetWorld()); It; ++It)
	{
		ALGEnemy* E = *It;
		if (!E || E->IsDead() || E->IsHidden()) continue;
		const FVector To = E->GetActorLocation() - At;
		const float Reach = B->ReachM * 100.f + E->GetCapsuleComponent()->GetScaledCapsuleRadius();
		if (To.Size2D() > Reach || FMath::Abs(To.Z) > 300.f) continue;
		if (!B->bArea && FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Fwd, To.GetSafeNormal2D()))) > B->ArcDeg * 0.5f) continue;
		FLGHit Hit;
		Hit.Damage = B->Damage;
		Hit.Stagger = B->bBreakGuard ? (B->bArea ? ELGStagger::Knockdown : ELGStagger::Heavy) : ELGStagger::Stagger;
		Hit.Push = B->Push;
		// (v2: a heavier stop than the chains' 0.05: 0.09 a blow, 0.13 the third, 0.16 the slam)
		Hit.HitStop = B->bArea ? 0.16f : B->bBreakGuard ? 0.13f : HammerCombo.Step == 2 ? 0.1f : 0.08f; // (each blow of the string its own stop)
		Hit.Source = ELGSource::Heavy;
		Hit.bBreakPoise = B->bBreakGuard;
		Hit.MoveId = FName(UTF8_TO_TCHAR(B->Id));
		Hit.From = At;
		Hit.Contact = E->GetActorLocation() + FVector(0, 0, 80.f);
		Hit.Side = HammerCombo.Step == 2 ? 0.8f : -0.8f;
		E->ReceiveHit(Hit);
		if (!E->WasDefended())
		{
			++Struck;
			LGAudio::Event(this, TEXT("hammer.impact"), Hit.Contact, 1.f, FString(B->Id));
		}
	}
	// pots, crates and tithe lanterns break under the hammer as under the chains
	if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
	{
		const float ReachCm = B->ReachM * 100.f;
		const FVector Tip = At + Fwd * ReachCm;
		TArray<ALGBreakable*> Struck2;
		for (const TWeakObjectPtr<ALGBreakable>& W : P->Breakables)
			if (ALGBreakable* U = W.Get())
				if (B->bArea ? FVector::Dist2D(U->GetActorLocation(), At) <= ReachCm + 60.f : U->TestSegment(At, Tip, 120.f)) Struck2.Add(U);
		for (ALGBreakable* U : Struck2) U->Break(At);
	}
	++HammerBlows;
	if (B->bArea)
	{
		++HammerSlams;
		const FVector Feet = At - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (ULGFXSubsystem* FX = GetWorld()->GetSubsystem<ULGFXSubsystem>())
		{
			FX->Spawn(TEXT("shockwave"), Feet + Fwd * 120.f, GetActorRotation(), 0.8f, 1.4f);
			FX->Spawn(TEXT("crack"), Feet + Fwd * 120.f, GetActorRotation(), 0.8f, 1.2f);
		}
		HammerRingAt = Feet + Fwd * 120.f;
		HammerRingLeft = 0.6f;
		LGAudio::Event(this, TEXT("hammer.slam"), Feet, 1.f, TEXT("HMS"));
		if (CameraRig) { CameraRig->AddTrauma(0.55f); CameraRig->Impact(0.9f, 0.f, -0.6f, 0.f); }
		// the lesson after Veyr ends with the first slam
		if (HammerLessonLeft > 0.f)
		{
			HammerLessonLeft = 0.f;
			UE_LOG(LogLastGod, Log, TEXT("Hammer lesson: done (a slam)"));
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>()) P->Toast(TEXT("That is the Warden's weight. It breaks what blades cannot"), ULGProgressSubsystem::Ember, 3.f);
		}
	}
	else if (Struck > 0 && CameraRig) { CameraRig->AddTrauma(B->bBreakGuard ? 0.35f : 0.2f); CameraRig->Impact(B->bBreakGuard ? 0.7f : 0.45f, HammerCombo.Step == 2 ? 0.8f : -0.8f, -0.3f, 0.f); }
	if (CVarQAHammer.GetValueOnGameThread()) UE_LOG(LogLastGod, Log, TEXT("Hammer: %s struck %d (blows %d, slams %d)"), UTF8_TO_TCHAR(B->Id), Struck, HammerBlows, HammerSlams);
}

// ---------------- the title card and the lesson (v2) ----------------
namespace
{
	constexpr float CardIn = 1.2f, CardHold = 3.6f, CardFade = 0.6f; // after the killing blow: in, held, out
	constexpr float LessonSeconds = 30.f;
	void TouchHighlight(const UObject* Ctx, FName Action)
	{
		const APlayerController* PC = UGameplayStatics::GetPlayerController(Ctx, 0);
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		if (ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr) T->SetHighlight(Action);
	}
	// HAMMER is lit while a shell stands near that no blade breaks and the hammer is on his back (never on Godslayer).
	// Another's light is never taken away or written over
	void LightHammer(const ALGCharacter* A, bool bOwned, bool bOut, bool bMayAct)
	{
		static const IConsoleVariable* On = IConsoleManager::Get().FindConsoleVariable(TEXT("lg.BeatPace"));
		bool bNear = false;
		if (bMayAct && bOwned && !bOut)
			if (const ULGAttackTokenSubsystem* Foes = A->GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
				for (const ALGEnemy* E : Foes->GetAlive())
					if (E->IsShelled() && FVector::Dist2D(E->GetActorLocation(), A->GetActorLocation()) <= LGCore::Beat::HammerLitMetres * 100.f) { bNear = true; break; }
		const bool bWant = bNear && LGCore::Beat::HammerLit(LGCore::Beat::Applies(!On || On->GetInt() != 0, ULGSaveSubsystem::Difficulty(A)), bOwned, bOut, bNear);
		if (!bWant && !GHammerDraw.bLit) return;
		const APlayerController* PC = UGameplayStatics::GetPlayerController(A, 0);
		const ALGHUD* Hud = PC ? Cast<ALGHUD>(PC->GetHUD()) : nullptr;
		ULGTouchWidget* T = Hud ? Hud->GetTouch() : nullptr;
		if (!T) { GHammerDraw.bLit = false; return; }
		const FName Swap(TEXT("IA_Swap")), Now = T->GetHighlight();
		if (bWant && Now.IsNone())
		{
			T->SetHighlight(Swap);
			if (!GHammerDraw.bLit) UE_LOG(LogLastGod, Log, TEXT("Hammer: the button is lit (a shell near)"));
			GHammerDraw.bLit = true;
		}
		else if (!bWant)
		{
			if (Now == Swap) T->SetHighlight(NAME_None);
			GHammerDraw.bLit = false;
		}
	}
}

void ALGCharacter::StartHammerCard()
{
	HammerCardT = 0.f;
	UE_LOG(LogLastGod, Log, TEXT("Hammer: title card"));
}

float ALGCharacter::HammerCardAlpha() const
{
	if (HammerCardT < CardIn) return 0.f;
	const float T = HammerCardT - CardIn;
	if (T < 0.4f) return T / 0.4f;
	if (T < CardHold) return 1.f;
	return FMath::Clamp(1.f - (T - CardHold) / CardFade, 0.f, 1.f);
}

void ALGCharacter::TickHammerCard(float Dt)
{
	// (real time: the kill's hit-stop and slow motion must not hold the card)
	const float Real = FMath::Min(static_cast<float>(FApp::GetDeltaTime()), 0.1f);
	(void)Dt;
	ALGEnemy::QAFinisherFrame(false);
	if (HammerCardT >= 0.f)
	{
		HammerCardT += Real;
		// the kill's wide shot held a second, then the lens is the fight's again (Veyr is dead: his tick no longer sets it)
		if (HammerCardT > 1.f && CameraRig) CameraRig->SetFinisherShot(0);
		if (HammerCardT >= CardIn + CardHold + CardFade)
		{
			HammerCardT = -1.f;
			// the lesson: the hammer out, the HAMMER button lit, and the hint until a slam lands (30 s at most); not over
			// the chapter's closing scene (a player who goes straight to the shrine: Chapter II's Rimeshell teaches it)
			if (!bCinematic)
			{
				HammerLessonLeft = LessonSeconds;
				HammerLessonToast = 0.f;
				if (bHammerOwned && !bHammerOut) ToggleHammer();
				UE_LOG(LogLastGod, Log, TEXT("Hammer lesson: started"));
			}
		}
	}
	if (HammerLessonLeft > 0.f)
	{
		HammerLessonLeft -= Real;
		HammerLessonToast -= Real;
		if (HammerLessonToast <= 0.f)
		{
			HammerLessonToast = 6.f;
			if (ULGProgressSubsystem* P = GetWorld()->GetSubsystem<ULGProgressSubsystem>())
				P->Toast(bHammerOut ? TEXT("Hold HEAVY and let go: the hammer SLAMS") : TEXT("HAMMER swaps it in: then hold HEAVY to slam"), ULGProgressSubsystem::Ember, 5.5f);
		}
		TouchHighlight(this, HammerLessonLeft > 0.f ? FName(bHammerOut ? TEXT("IA_Heavy") : TEXT("IA_Swap")) : FName(NAME_None));
		if (HammerLessonLeft <= 0.f) UE_LOG(LogLastGod, Log, TEXT("Hammer lesson: timed out"));
		// (a bot's run: the slam comes from its HEAVY taps under lg.QAHammer; otherwise it simply times out)
	}
	else if (bHammerLessonLit)
	{
		TouchHighlight(this, NAME_None);
	}
	bHammerLessonLit = HammerLessonLeft > 0.f;
	if (!bHammerLessonLit) LightHammer(this, bHammerOwned, bHammerOut, !bCinematic && !FinisherFoe.IsValid() && !Health->IsDead());
}
