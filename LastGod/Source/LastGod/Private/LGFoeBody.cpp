// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// the wiring of
// LGCore/LGFoePose.h into ALGEnemy. What he shows, when and how fast is there, tested without the engine; here his body is only
// asked for it and moved. All of it belongs to rule 3 (lg.FoeOpenings 0, or lg.FoeRules 0, plays as 1.0.49), and whatever has
// no clip in this build plays as it did before.
//   the swing   PlaySwing: a clip's stroke arrives with the blow, instead of 0.1 to 0.8 s before it. A long tell is not one raised
//               arm for three seconds: GatherSwing
//   the rest    ShowRest, right behind the line that sends him into Recover: from here on the pose runs by the state's own time. A
//               boss's strike lasts half a second past his blow: he goes down out of the swing (FallAhead)
//   the reel    a blow plays its reel over the pose, and he goes back to being spent; a light one only rocks him in it
//   the holds   a stagger nobody gave a pose to (a chain, a hook, a full Break gauge): once his reel is over, RestAgain
// A pose is a paused montage put where the time says (LGAnim::PlayFrom, Seek): it cannot run on, and it never moves the capsule.
#include "LGEnemy.h"
#include "LGAnim.h"
#include "LGAnimInstance.h"
#include "LGAttackTokenSubsystem.h"
#include "LGCharacter.h"
#include "LGMotion.h"
#include "LGSave.h"
#include "LastGod.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

namespace FB = LGCore::FoeBrain;
namespace FP = LGCore::FoePose;

namespace
{
	FName FoeBodyKey(const char* Clip) { return FName(*FString::Printf(TEXT("Pose_%s"), UTF8_TO_TCHAR(Clip))); }
	constexpr float FoeBodyDragged = 150.f; // cm/s: a chain hauls him, he has no time to kneel
	constexpr double FoeBodyStepS = 0.6;    // two who go down within this and FoeBodySideCm of each other look like dancers
	constexpr float FoeBodySideCm = 1200.f;
}

FP::EBody ALGEnemy::PoseBody() const
{
	const USkeletalMeshComponent* M = GetMesh();
	const UObject* Worn = M ? M->GetSkeletalMeshAsset() : nullptr;
	const FB::EFoe F = BrainKind();
	if (!PoseMesh.IsValid() || PoseMesh.Get() != Worn || PoseFoe != F)
	{
		PoseMesh = Worn;
		PoseFoe = F;
		PoseWears = FP::BodyOf(TCHAR_TO_UTF8(*LGAnim::BodyName(this)), F);
	}
	return PoseWears;
}

// ---------------- the swing on its blow ----------------
// how far into the strike his blow counts (the numbers of TickStrike, TickKindStrike and TickVeyrStrike)
float ALGEnemy::BlowCountsAt() const
{
	if (!KindAttack.IsNone()) return KindAttack == TEXT("grab") || KindAttack == TEXT("bash") ? 0.24f : 0.08f;
	using VF = LGCore::VeyrFight;
	if (Kind == ELGFoeKind::Veyr && VeyrPhased() && (VeyrAttack == static_cast<uint8>(VF::EAttack::Sweep) || VeyrAttack == static_cast<uint8>(VF::EAttack::Howl))) return 0.12f;
	return bLunge ? 0.18f : 0.06f;
}

void ALGEnemy::PlaySwing(FName Key, float Length, float LeadS)
{
	bSwingBig = Key == TEXT("Foe_Heavy");
	SwingKey = Key;
	SwingIs = SwingWas = nullptr;
	bSwingLetGo = false;
	if (const FP::Swing* S = Rule(FB::Openings) ? FP::SwingOf(PoseBody(), LastBlow, bSwingBig) : nullptr)
	{
		const float C = MindClock(), Lead = LeadS >= 0.f ? LeadS : (Timer + BlowCountsAt()) / C;
		const FP::SwingStart At = FP::StartSwing(*S, Lead, static_cast<float>(GetActorScale3D().Z));
		if (LGAnim::PlayFrom(this, S->Key, At.From, At.Rate / C, At.Blend * C, false))
		{
			DropPose(); // (this clip has the body now)
			SwingIs = SwingWas = S;
			SwingKey = S->Key;
			SwingLead = LeadS;
			bSwingLetGo = S->LetGo > 0.f;
			UE_LOG(LogLastGod, Log, TEXT("FoeSwing: %s %s, its blow in %.2f s (from %.2f s of the clip, x%.2f)"), *GetName(), UTF8_TO_TCHAR(S->Clip), Lead, At.From, At.Rate);
			return;
		}
	}
	if (LGAnim::Play(this, Key, Length) > 0.f) DropPose();
	else if (PosePlay.bOn) StopPose();
}

// a long tell: he gathers (a pose of its own), and SwingS before the blow counts the swing begins. Nothing to gather with, or no
// time for it: the swing at once
void ALGEnemy::GatherSwing(FName Key, float Length, float SwingS)
{
	GatherKey = Key;
	GatherLength = Length;
	GatherSwingS = SwingS;
	const float For = (Timer + BlowCountsAt()) / MindClock() - SwingS;
	if (For < FP::GatherFrom || !ShowPose(FP::EMoment::Gather, For)) PlaySwing(Key, Length);
}

void ALGEnemy::TickSwing(float Dt)
{
	if (bSwingLetGo && SwingWas)
	{
		// (a clip that goes on into something else: out of it in time, or as soon as he has something else to do)
		const float At = LGAnim::Position(this, SwingKey);
		const bool bHis = State == ELGFoeState::Windup || State == ELGFoeState::Strike || State == ELGFoeState::Recover || State == ELGFoeState::Stagger || MardunDive.Active() || InBossMove();
		if (At < 0.f) bSwingLetGo = false;
		else if (At >= SwingWas->LetGo || !bHis)
		{
			LGAnim::Stop(this, SwingKey, 0.2f * MindClock());
			SwingIs = nullptr;
			bSwingLetGo = false;
		}
	}
	if (!SwingIs) return;
	const float At = LGAnim::Position(this, SwingKey), C = MindClock();
	if (At < 0.f || !Rule(FB::Openings)) { SwingIs = nullptr; return; }
	float Left = 0.f;
	if (SwingLead >= 0.f) Left = SwingLead = FMath::Max(0.f, SwingLead - Dt / C);
	else if (State == ELGFoeState::Windup) Left = (Timer - Dt + BlowCountsAt()) / C;
	else if (State == ELGFoeState::Strike && !bHit) Left = (BlowCountsAt() - AttackTime - Dt) / C;
	else if (State != ELGFoeState::Strike && State != ELGFoeState::Recover && !InBossMove())
	{
		// he has let the blow go (a step back, a chain): no stroke at nothing
		LGAnim::Stop(this, SwingKey, 0.15f * C);
		SwingIs = nullptr;
		return;
	}
	LGAnim::SetRate(this, SwingKey, FP::SwingRate(*SwingIs, At, Left, static_cast<float>(GetActorScale3D().Z)) / C);
	if (Left <= 0.f) SwingIs = nullptr; // (it has counted: he follows through at the clip's own pace)
}

// ---------------- a pose ----------------
// not his own master: dead, thrown, held, down, in a finisher, a dive or a reveal, or out of sight. (Mardun hauled out of the
// ice wrenches at it, a clip each pulse: LGFoes.cpp)
bool ALGEnemy::PoseBarred() const
{
	if (IsDead() || bAir || IsHidden() || InFinisher() || SignatureLeft > 0.f || SubmergeLeft > 0.f || MardunDive.Active() || (Kind == ELGFoeKind::Mardun && FrozenLeft > 0.f)) return true;
	switch (State)
	{
	case ELGFoeState::Air: case ELGFoeState::Down: case ELGFoeState::Getup: case ELGFoeState::Held: case ELGFoeState::Finished: case ELGFoeState::Dead: return true;
	default: return false;
	}
}

// is he still doing what the pose is for
bool ALGEnemy::PoseFits() const
{
	if (PoseIs == FP::EMoment::Reach) return BossMove == LGCore::BossMoves::EMove::Grab && BossMoveStep == 0;
	if (PoseIs == FP::EMoment::Dodge) return BossMove == LGCore::BossMoves::EMove::Dodge || BossMove == LGCore::BossMoves::EMove::Reposition;
	if (InBossMove()) return false;
	switch (PoseIs)
	{
	case FP::EMoment::Gather: return State == ELGFoeState::Windup;
	case FP::EMoment::Guard: case FP::EMoment::Stop: return State == ELGFoeState::Chase || State == ELGFoeState::Idle;
	case FP::EMoment::Rise: return RiseLeft > 0.f;
	case FP::EMoment::Draw: return State == ELGFoeState::Windup && KindAttack == TEXT("aim");
	default: return State == ELGFoeState::Recover || State == ELGFoeState::Stagger || (bFell && State == ELGFoeState::Strike);
	}
}

float ALGEnemy::PoseLeft(float Dt) const
{
	float Left = Timer;
	if (State == ELGFoeState::Strike) Left += RestAhead(); // (down out of his swing already, FallAhead)
	if (State == ELGFoeState::Stagger)
	{
		if (Kind != ELGFoeKind::Mardun) Left = FMath::Max(Left, FrozenLeft);            // (hooked: he stays bound for all of it)
		if (Kind == ELGFoeKind::Thornwarden) Left = FMath::Max(Left, ExposedLeft);       // (he stays down while his tail is bare)
	}
	return Left - Dt;
}

bool ALGEnemy::CanPose(FP::EMoment M) const
{
	return Rule(FB::Openings) && !PoseBarred() && HasClips(FP::PlanOf(PoseBody(), M, IsBoss()));
}

bool ALGEnemy::HasClips(const FP::Plan& P) const
{
	for (int I = 0; I < P.N; ++I) if (!LGAnim::Has(const_cast<ALGEnemy*>(this), FoeBodyKey(P.R[I]->Clip))) return false;
	return !P.Empty();
}

int32 ALGEnemy::WayNow(FP::EMoment M) const
{
	constexpr int Most = 16;
	const char* Others[Most];
	int N = 0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (const ULGAttackTokenSubsystem* Tokens = IsBoss() ? nullptr : GetWorld()->GetSubsystem<ULGAttackTokenSubsystem>())
		for (const TWeakObjectPtr<ALGEnemy>& O : Tokens->GetEnemies())
			if (N < Most && O.IsValid() && O.Get() != this && O->Resting() && Now - O->PoseBeganAt < FoeBodyStepS && FVector::Dist2D(O->GetActorLocation(), GetActorLocation()) < FoeBodySideCm) Others[N++] = O->PoseBegan;
	return FP::WayOf(PoseBody(), M, IsBoss(), FoeId + RestNth, Others, N);
}

bool ALGEnemy::ShowPose(FP::EMoment M, float OwnS, float WaitS)
{
	PoseOwed = FP::EMoment::None;
	const float C = MindClock(), Left = OwnS >= 0.f ? OwnS : PoseLeft(0.f) / C;
	if (Left <= 0.f || !CanPose(M)) return false;
	const FName Before = PoseKey;
	FP::Plan P = FP::PlanOf(PoseBody(), M, IsBoss(), WayNow(M));
	if (!HasClips(P)) P = FP::PlanOf(PoseBody(), M, IsBoss());
	if (OwnS < 0.f && M != FP::EMoment::GuardBroken) FP::Vary(P, FoeId, RestNth++); // (a guard, a roar, a knocked shield: at once)
	P.Wait = FMath::Max(P.Wait, WaitS);
	PosePlay.Start(P);
	PoseBegan = P.R[0]->Clip;
	PoseBeganAt = GetWorld()->GetTimeSeconds();
	PoseIs = M;
	PoseOwn = OwnS;
	PoseKey = NAME_None;
	StepPose(0.f, Left);
	if (PoseKey.IsNone())
	{
		// nothing to see yet: he follows his blow through and stays at the end of it until he takes the weapon back
		if (!Before.IsNone()) LGAnim::Stop(this, Before, 0.14f * C); // (never left standing: a paused clip does not let go)
		bSwingHeld = PosePlay.bOn && LGAnim::HoldEnd(this, SwingKey);
	}
	if (PosePlay.bOn) UE_LOG(LogLastGod, Log, TEXT("FoePose: %s (%s) %s for %.2f s"), *GetName(), UTF8_TO_TCHAR(FP::NameOf(PoseBody())), UTF8_TO_TCHAR(FP::NameOf(M)), Left);
	return PosePlay.bOn;
}

void ALGEnemy::StepPose(float DtS, float LeftS)
{
	const FP::Frame F = PosePlay.Step(DtS, LeftS);
	if (!PosePlay.bOn) { StopPose(FP::OverBlend(IsBoss())); return; }
	if (!F.Part) return;
	if (!F.bNew) { LGAnim::Seek(this, PoseKey, F.At); return; }
	const FName Key = FoeBodyKey(F.Part->Clip);
	if (!LGAnim::PlayFrom(this, Key, F.At, 1.f, F.Blend * MindClock(), true)) { StopPose(); return; }
	PoseKey = Key;
	SwingIs = nullptr;
	bSwingHeld = bSwingLetGo = false;
	// (the mannequin's rig stoops under any clip, 15 cm: these are as low as they were made)
	if (ULGAnimInstance* Rig = Cast<ULGAnimInstance>(GetMesh()->GetAnimInstance())) bPoseUpright = Rig->bNoCrouch = true;
}

void ALGEnemy::StopPose(float BlendOut)
{
	const float Out = BlendOut * MindClock();
	if (!PoseKey.IsNone()) LGAnim::Stop(this, PoseKey, Out);
	if (bSwingHeld) LGAnim::Stop(this, SwingKey, Out);
	DropPose();
}

void ALGEnemy::DropPose()
{
	PosePlay.Stop();
	PoseIs = FP::EMoment::None;
	PoseKey = NAME_None;
	PoseOwn = -1.f;
	bSwingHeld = bFell = false;
}

// ---------------- which ----------------
void ALGEnemy::ShowRest(bool bJustNow)
{
	const bool bDown = bFell && Resting();
	bFell = false;
	if (!InOpening() || bDown) return; // (down out of his swing already: it runs on by the rest's own time)
	FP::EMoment M = FP::PickRest(BrainKind(), LastBlow, bStringBlow, !bBlowLanded, Timer / MindClock(), bSwingBig, bRedBlow);
	if (IsBoss() && ExposedLeft > 0.f)
	{
		// his weak point is open: he does not bend over it. Veyr's is his chest, and he is spent for as long as it is bare
		if (Kind == ELGFoeKind::Veyr) { M = FP::EMoment::Chest; Timer = FMath::Max(Timer, ExposedLeft); }
		else if (Kind != ELGFoeKind::Thornwarden) M = bSwingBig ? FP::EMoment::RestHeavy : FP::EMoment::Rest;
	}
	ShowPose(M, -1.f, bJustNow && IsBoss() && FP::Falls(M) ? (SwingWas ? SwingWas->Fall : FP::FallFrom) : 0.f);
}

// ---------------- down out of the swing ----------------
// what a special blow (TickKindStrike) asks for behind it, before the mode, his pace and rule 3
float ALGEnemy::KindRest() const
{
	using MF = LGCore::MardunFight;
	const int32 Ph = MF::PhaseFor(GetHealthFraction());
	if (Kind == ELGFoeKind::Mardun) return MardunFightOn() ? MF::Recover(Ph, MardunDiff()) : MF::RecoverSeconds(Ph);
	return IsBoss() ? 1.1f : 1.0f + (bPunished ? 0.45f : 0.f);
}

// and what SetState will make of it
float ALGEnemy::RestAhead() const
{
	const float Authored = KindRest();
	if (bDummy) return Authored;
	const LGCore::Difficulty::EMode M = ULGSaveSubsystem::Difficulty(this);
	const float K = Kind == ELGFoeKind::Mardun && MardunFightOn() ? 1.f : Unleashed() ? LGCore::Difficulty::UnleashedRecover(M) * ThinPace() : LGCore::Difficulty::RecoverScale(M);
	return RestOf(Authored, Authored * K, bPerfectRest);
}

bool ALGEnemy::StringReaches(float Dist) const
{
	using MF = LGCore::MardunFight;
	if (Kind == ELGFoeKind::Mardun) return GetHealthFraction() > MF::FinishAt + 0.001f && (!MardunFightOn() || MF::InReach(MF::FollowUp(TCHAR_TO_UTF8(*KindAttack.ToString().ToLower())), Dist));
	return !Rule(FB::Turns) || (Dist <= FMath::Max(3.6f, 2.8f * BossReachScale()) && !LedgeHolds()); // (MindString's own line)
}

// his blow has been, and the strike has half a second to run: he would be back in his stand by its end, and drop only then
void ALGEnemy::FallAhead()
{
	PoseOwed = FP::EMoment::None;
	const ALGCharacter* A = Arin();
	if (!IsBoss() || !bHit || KindAttack.IsNone() || ComboLeft > 0 || InBossMove() || ExposedLeft > 0.f || !A || A->IsCinematic()) return;
	const float C = MindClock();
	if ((AttackTime - BlowCountsAt()) / C < (SwingWas ? SwingWas->Fall : FP::FallFrom)) return;
	const bool bMayString = KindAttack == TEXT("slam") || KindAttack == TEXT("sweep");
	if (Kind == ELGFoeKind::Mardun && MardunFightOn() && KindAttack == TEXT("slam")) return; // (his anchor is in the ice from the blow on: TickKindStrike)
	if (bMayString && KindStringLeft > 0)
	{
		// (his string goes on while Arin is where the next blow finds him. Gone from there, it ends here)
		if (StringReaches(static_cast<float>(FVector::Dist2D(A->GetActorLocation(), GetActorLocation())) / 100.f)) return;
		KindStringLeft = 0;
	}
	const FP::EMoment M = FP::PickRest(BrainKind(), LastBlow, bStringBlow, !bBlowLanded, RestAhead() / C, bSwingBig, bRedBlow);
	if (!FP::Falls(M) || !CanPose(M)) return;
	ShowPose(M);
	bFell = PosePlay.bOn;
}

// ---------------- down again ----------------
void ALGEnemy::SinkBack(FP::EMoment M, float LeftS)
{
	M = FP::Back(PoseBody(), M, IsBoss(), bSwingBig, LeftS);
	bPoseRefused = M == FP::EMoment::None || !ShowPose(M); // (asked once: SetState lets the next stagger ask again)
}

void ALGEnemy::RestAgain(float Dt, float MovedCmS)
{
	if (State != ELGFoeState::Stagger && State != ELGFoeState::Recover) { PoseOwed = FP::EMoment::None; return; }
	if (bPoseRefused || (State == ELGFoeState::Recover && PoseOwed == FP::EMoment::None)) return;
	const ALGCharacter* A = Arin();
	if (MovedCmS > FoeBodyDragged || LGAnim::Busy(this) || InBossMove() || (Kind == ELGFoeKind::Veyr && VeyrPhased() && VeyrState.InTurn()) || (A && A->IsCinematic())) return;
	const float Left = PoseLeft(Dt) / MindClock();
	FP::EMoment M = PoseOwed != FP::EMoment::None ? FP::Anew(PoseOwed, IsBoss(), Left) : BrokenLeft > 0.f ? FP::EMoment::Broken : FP::PickOwed(IsBoss(), Left);
	if (IsBoss() && ExposedLeft > 0.f && Kind != ELGFoeKind::Thornwarden) M = Kind == ELGFoeKind::Veyr ? FP::EMoment::Chest : FP::EMoment::None;
	if (M == FP::EMoment::None) bPoseRefused = true; else SinkBack(M, Left);
}

bool ALGEnemy::GuardBroke()
{
	if (!FP::Exactly(PoseBody(), FP::EMoment::GuardBroken, IsBoss()).Empty() && ShowPose(FP::EMoment::GuardBroken)) return true;
	OwePose(FP::EMoment::GuardBroken);
	return false;
}

bool ALGEnemy::PoseLow() const
{
	if (!PosePlay.Clip || !PosePlay.Low()) return false;
	switch (PoseIs)
	{
	case FP::EMoment::Rest: case FP::EMoment::RestHeavy: case FP::EMoment::Spent: case FP::EMoment::SpentShort:
	case FP::EMoment::Stuck: case FP::EMoment::Held: case FP::EMoment::Broken: case FP::EMoment::GuardBroken: return true;
	default: return false; // (thrown back with his chest bare, roaring, reaching: upright)
	}
}

// a blow lands where Arin's chain is, at the height of his hand (HandleSweep): over a man on his knees that is the air above his head,
// and there he would bleed
FVector ALGEnemy::OnHim(const FVector& Contact) const
{
	const USkeletalMeshComponent* M = GetMesh();
	if (!M || Contact.IsZero() || !PoseLow()) return Contact;
	FVector On = Contact;
	double Top = -1e9;
	for (const TCHAR* Bone : { TEXT("head"), TEXT("spine_03") }) if (M->GetBoneIndex(FName(Bone)) != INDEX_NONE) Top = FMath::Max(Top, M->GetBoneLocation(FName(Bone)).Z);
	if (Top > -1e8) On.Z = FMath::Min(On.Z, Top - 10.0 * GetActorScale3D().Z);
	return On;
}

// killed out of a pose: his frozen body goes over about his feet (ALGEnemy::StartTopple). Which way, how far, and how high he has to
// be kept for it: LGFoePose.h, Topple. All of it in the actor's space: he crumbles by its scale (TickFinish), and lies as he shrinks
bool ALGEnemy::ToppleLow(const FVector& Away)
{
	const USkeletalMeshComponent* M = GetMesh();
	if (!M) return false;
	const float Now = CoreTopAboveFeet();
	const FTransform Here = GetActorTransform();
	const auto Flat = [&Here](const FVector& D, float Deg)
	{
		const FVector V = Here.InverseTransformVectorNoScale(D).GetSafeNormal2D() * Deg;
		return FP::Lean{ static_cast<float>(V.X), static_cast<float>(V.Y) };
	};
	// (his bones with the lean taken off; its twist stays with him)
	LeanDir = PrevLeanDir.IsNearlyZero() ? Away : PrevLeanDir;
	LeanDeg = 0.f;
	ApplyBodyRotation();
	ToppleAt = Here.InverseTransformPosition(M->GetComponentLocation());
	TArray<FP::Joint> Bones;
	bool bTrunk = false;
	for (int32 I = 0; I < M->GetNumBones(); ++I)
	{
		const FName Bone = M->GetBoneName(I);
		const int Part = FP::PartOf(TCHAR_TO_UTF8(*Bone.ToString().ToLower()));
		if (Part == 0) continue;
		const FVector At = Here.InverseTransformPosition(M->GetBoneLocation(Bone)) - ToppleAt;
		Bones.Add({ static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z), Part == 2 });
		bTrunk |= Part == 2;
	}
	if (!bTrunk) return false;
	ToppleOver = FP::ToppleOf(Bones.GetData(), Bones.Num(), Flat(PrevLeanDir, PrevLeanEff), Flat(Away, 1.f));
	ToppleFor = FP::Topple::Seconds(static_cast<float>(GetActorScale3D().Z));
	bToppleRaised = true;
	ToppleStep(0.f);
	ApplyBodyRotation();
	const FP::Lean To = ToppleOver.To;
	UE_LOG(LogLastGod, Log, TEXT("FoePose: %s killed in his opening, %.0f cm high: from a lean of %.0f degrees he goes over %s, %.0f degrees in %.2f s, raised %.0f cm"), *GetName(), Now, PrevLeanEff,
		To.X < -0.7f * To.Deg() ? TEXT("backwards") : To.X > 0.7f * To.Deg() ? TEXT("forwards") : TEXT("on his side"), To.Deg(), ToppleFor, ToppleOver.Up(1.f));
	return true;
}

void ALGEnemy::ToppleStep(float Gone)
{
	const FP::Lean L = ToppleOver.At(Gone);
	LeanDeg = L.Deg();
	if (LeanDeg > 0.1f) LeanDir = GetActorTransform().TransformVectorNoScale(FVector(L.X, L.Y, 0.0)).GetSafeNormal2D();
	ToppleUp = ToppleOver.Up(Gone);
}

// a cut into a foe who is spent rocks him where he is: a reel for each would stand him up again. (Outside a stagger a cut
// never had a reel.) Anything heavier has its reel, and he sinks back after it
bool ALGEnemy::PoseTakes(const FLGHit& Hit) const
{
	if (!PosePlay.bOn || !PosePlay.Clip) return false;
	if (Kind == ELGFoeKind::Veyr && PoseIs == FP::EMoment::Turn && VeyrState.InTurn()) return true; // (nothing lands on him then)
	if (!Resting() || PoseIs == FP::EMoment::Roar || PoseIs == FP::EMoment::Threat || PoseIs == FP::EMoment::Reload) return false;
	return (Hit.Source == ELGSource::Sword || Hit.Source == ELGSource::Chain) && !Hit.bBreakPoise && (Hit.Stagger == ELGStagger::Flinch || Hit.Stagger == ELGStagger::Stagger);
}

// ---------------- every frame ----------------
void ALGEnemy::TickPose(float Dt)
{
	[[maybe_unused]] const FThink Think;
	const float MovedCmS = static_cast<float>(FVector::Dist2D(GetActorLocation(), PoseAt)) / FMath::Max(Dt, 0.001f);
	PoseAt = GetActorLocation();
	if (IsDead()) { DropPose(); SwingIs = nullptr; return; } // (killed in it he falls from it: Die, LGEnemy.cpp)
	TickSwing(Dt);
	const ALGCharacter* A = Arin();
	const bool bScene = A && A->IsCinematic();
	if (bProwls && (State != ELGFoeState::Chase || bScene)) { bProwls = false; Creeps = FP::Prowl(); LGMotion::SetProwl(this, false); } // (in a scene TickChase does not run: nobody else would give it back)
	const float C = MindClock();
	if (SpinLeft > 0.f)
	{
		if (State == ELGFoeState::Recover) AddActorWorldRotation(FRotator(0.f, SpinDeg * FMath::Min(SpinLeft, Dt) / (SpinS * C), 0.f));
		SpinLeft -= Dt;
	}
	if (bPoseUpright && !PosePlay.bOn)
	{
		// (given back once nothing of it shows any more)
		ULGAnimInstance* Rig = Cast<ULGAnimInstance>(GetMesh()->GetAnimInstance());
		if (!Rig || LGAnim::Busy(this) || !Rig->IsAnyMontagePlaying()) { bPoseUpright = false; if (Rig) Rig->bNoCrouch = false; }
	}
	if (!PosePlay.bOn)
	{
		if (!Rule(FB::Openings) || PoseBarred()) return;
		if (State == ELGFoeState::Strike) FallAhead(); else RestAgain(Dt, MovedCmS);
		return;
	}

	const float DtS = Dt / C;
	if (PoseIs == FP::EMoment::Gather && State == ELGFoeState::Windup)
	{
		// (by the blow's own time, whatever has become of it: the swing always comes)
		PoseOwn = FMath::Max(0.f, (Timer - Dt + BlowCountsAt()) / C - GatherSwingS);
		if (PoseOwn <= 0.f || bScene || !Rule(FB::Openings)) { PlaySwing(GatherKey, GatherLength); return; }
	}
	else if (PoseOwn >= 0.f) PoseOwn = FMath::Max(0.f, PoseOwn - DtS);
	const float Left = PoseOwn >= 0.f ? PoseOwn : PoseLeft(Dt) / C;
	if (!Rule(FB::Openings) || PoseBarred() || !PoseFits() || (bScene && PoseIs != FP::EMoment::Roar && PoseIs != FP::EMoment::Turn))
	{
		StopPose(State == ELGFoeState::Chase && PosePlay.Rising() ? FP::OverBlend(IsBoss()) : 0.14f); // (his rest is over, and he is up)
		return;
	}
	// a boss's weak point opens under him: he straightens up from it
	if (ExposedLeft > 0.f && IsBoss() && Kind != ELGFoeKind::Thornwarden && PoseIs != FP::EMoment::Chest && PoseLow()) { StopPose(0.3f); return; }
	// a chain hauls him: nobody slides over the ground on his knee. He is pulled off it, and goes down again where he is let go.
	// (The shove of a blow is no haul)
	if (Resting() && PosePlay.Clip && !IsBoss() && MovedCmS > FoeBodyDragged + 2.f * static_cast<float>(Knock.Size()))
	{
		const FP::EMoment M = PoseIs;
		StopPose(0.12f);
		LGAnim::Play(this, TEXT("Foe_Hit"), 0.7f);
		OwePose(M);
		return;
	}
	// he means to walk
	if (bWantsMove && (PoseIs == FP::EMoment::Stop || (PoseIs == FP::EMoment::Guard && !GuardStands()))) { StopPose(0.2f); return; }
	if (PosePlay.Clip && LGAnim::Position(this, PoseKey) < 0.f)
	{
		// another clip has the body: a guard or a roar is over then, a rest waits for it (and a gathering: its swing is to come)
		if (PoseOwn >= 0.f && PoseIs != FP::EMoment::Gather) { DropPose(); return; }
		PosePlay.Again();
	}
	// his time was set longer (a hook, a chain, the tail burned again) and he is getting up already: down again, for all of it
	if (Resting() && PosePlay.Outlived(Left))
	{
		const FP::EMoment M = PoseIs;
		StopPose(0.25f);
		OwePose(M);
		return;
	}
	if (!PosePlay.Clip)
	{
		if (LGAnim::Busy(this) && LGAnim::Position(this, SwingKey) < 0.f)
		{
			// (his reel: it has its whole time. A rest that had not begun to show is then asked for anew, RestAgain)
			if (PosePlay.I < 0) DropPose(); else PosePlay.Wait(DtS, Left);
			return;
		}
		// (down for a third of a second and up again is a hiccup: then he takes his weapon up where he stands)
		if (Resting() && PosePlay.I >= 0 && !PosePlay.GoesBack(Left))
		{
			const FP::EMoment M = PoseIs;
			StopPose(0.25f);
			SinkBack(M, Left);
			return;
		}
	}
	StepPose(DtS, Left);
}
